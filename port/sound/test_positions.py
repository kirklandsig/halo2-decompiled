"""Placed sounds (routing.c), every sample of them worked out here as well: their shares of the four speakers, their send to
the rooms, and the glide of their gains from move to move. positions_test.c plays them on the test clock."""
import math

from test_reference import single
from test_speakers import answer_problems

# A 3D voice's bins: 6 front left, 7 front right, 8 rear left, 9 rear right. Once the game has selected its positional
# processing they take the source's left and right shares (the pan) times its front and rear shares (its direction along the
# listener's forward axis), each split by equal power. On two speakers a side's front and rear come to the root of their
# squares. Without the selection all four keep the pan's two levels.
POSITIONS = ((0, 0, 2), (-3, 0, 0), (3, 0, 0), (0, 0, -1), (-1, 0, 1), (1.5, 0, -0.5), (0, 2, 0), (1, -1, 2),
             (-2, 0.5, -3), (0, 0, 0))
SOUND_FRAMES = 4800
UP = (0.0, 1.0, 0.0)
FACINGS = {"ahead": (0.0, 0.0, 1.0), "turned": (1.0, 0.0, 0.0)}


def known_sound(count):
    """The test programs' sound: no sample is nothing, and every other one is below it"""
    return [(-1 if i % 2 else 1) * (3000 + (i * 7919 & 0xffffffff) % 5000) for i in range(count)]


def position_gains(at, forward, light):
    """The gains of bins 6 to 9 for a source AT a place, for a listener who faces FORWARD: routing.c's operations in its own
    order. LIGHT: with the game's selection"""
    x, y, z = (float(c) for c in at)
    distance = math.sqrt(x * x + y * y + z * z)
    rx = UP[1] * forward[2] - UP[2] * forward[1]
    ry = UP[2] * forward[0] - UP[0] * forward[2]
    rz = UP[0] * forward[1] - UP[1] * forward[0]
    width = math.sqrt(rx * rx + ry * ry + rz * rz)
    lateral = (rx * x + ry * y + rz * z) / width if width > 0 else x
    pan = max(-1.0, min(lateral / distance if distance > 0 else 0.0, 1.0))
    left, right = math.sqrt((1 - pan) / 2), math.sqrt((1 + pan) / 2)
    if not light:
        return {6: left, 7: right, 8: left, 9: right}
    fx, fy, fz = forward
    length = math.sqrt(fx * fx + fy * fy + fz * fz)
    ahead = (fx * x + fy * y + fz * z) / length if length > 0 else z
    along = max(-1.0, min(ahead / distance if distance > 0 else 0.0, 1.0))
    front, rear = math.sqrt((1 + along) / 2), math.sqrt((1 - along) / 2)
    return {6: left * front, 7: right * front, 8: left * rear, 9: right * rear}


def on_two_speakers(front, rear):
    """The scale at which a side's two shares come out of the one speaker of that side"""
    both = front + rear
    return math.sqrt(front * front + rear * rear) / both if both > 0 else 1.0


def played_gains(gains, width):
    """position_gains' four as WIDTH speakers play them. Front and rear stand to each other alike on both sides, so either
    side with any sound gives the scale for two"""
    if width == 6:
        return gains
    side = 6 if gains[6] + gains[8] > gains[7] + gains[9] else 7
    scale = on_two_speakers(gains[side], gains[side + 2])
    return {b: gain * scale for b, gain in gains.items()}


def placed_frame(gains, x, width):
    """The output's frame for the sample X"""
    if width == 6:
        return round(gains[6] * x), round(gains[7] * x), 0, 0, round(gains[8] * x), round(gains[9] * x)
    return round(gains[6] * x + gains[8] * x), round(gains[7] * x + gains[9] * x)


def on_front(value, width):
    """A frame with VALUE on both speakers in front"""
    return (value, value) + (0,) * (width - 2)


def sound_runs(recording):
    """The stretches of a recording with any sound: (first frame, the frame after it)"""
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
        if recording.frame(start + k) != frame:
            return [f"{what}, frame {k}: {recording.frame(start + k)}, not {frame}"]
    return []


def capture_places(bench, channels, light, listener, mode=None):
    """One capture of positions_test: the recording and the problems that every one may have"""
    recording = bench.record("positions_test", ["positions", "light" if light else "plain", listener] + [mode] * bool(mode),
                             channels)
    return recording, answer_problems(recording.lines, channels) + ([recording.said] if recording.said else [])


def positions_part(bench, check):
    """A sound at each of the positions in turn"""
    bench.program("positions_test")
    for label, channels, light, listener in (
            ("six speakers, the listener facing +Z", 6, True, "ahead"),
            ("six speakers, the listener turned to face +X", 6, True, "turned"),
            ("the stereo pair, as loud at each", 2, True, "ahead"),
            ("six speakers without the game's selection: the four keep the pan's two levels", 6, False, "ahead")):
        recording, problems = capture_places(bench, channels, light, listener)
        runs = sound_runs(recording)
        if [stop - start for start, stop in runs] != [SOUND_FRAMES] * len(POSITIONS):
            problems.append(f"sounds {runs}")
        for (start, _), at in zip(runs, POSITIONS):
            gains = played_gains(position_gains(at, FACINGS[listener], light), channels)
            if channels == 2 and abs((gains[6] + gains[8]) ** 2 + (gains[7] + gains[9]) ** 2 - 1) > 1e-9:
                problems.append(f"{at}: not the sound's own level")
            problems += first_wrong(recording, start, (placed_frame(gains, x, channels) for x in known_sound(SOUND_FRAMES)),
                                    f"position {at}")
        check(f"{label} ({len(POSITIONS)} positions, {SOUND_FRAMES} frames each, every channel)", problems)


# The rooms' bin 10. Where the game places a sound itself it gives this bin the sound's whole power, wherever it is, so the
# port gives the rooms a placed source at its whole level. Without the selection they take the mean of the pan's two sides.
# Here the first room is one reflection at full level after ROOM_DELAY_FRAMES, so what the bin took comes back by itself.
ROOM_DELAY_FRAMES = 7200
ROOM_LINE = f"ROOM 9 {ROOM_DELAY_FRAMES}"


def reflection(left, right, x):
    """What the room gives back of the sample X, whose sides it took at two levels: its line holds single precision"""
    return round(single((left * x + right * x) / 2))


def room_sends_part(bench, check):
    bench.program("positions_test")
    whole = "the room returns each sound whole, the same at every position"
    for label, channels, light, listener, mode in (
            (f"six speakers, the listener facing +Z: {whole}", 6, True, "ahead", "room"),
            (f"six speakers, the listener turned to face +X: {whole}", 6, True, "turned", "room"),
            (f"the stereo pair: {whole}", 2, True, "ahead", "room"),
            ("six speakers without the game's selection: the rooms take the mean of the pan's two sides", 6, False, "ahead", "room"),
            (f"six speakers after sounds with an infinite place, distance and room loss: {whole}", 6, True, "ahead", "lost")):
        recording, problems = capture_places(bench, channels, light, listener, mode)
        if ROOM_LINE not in recording.lines:
            problems.append("the room was not programmed")
        if mode == "lost":          # the three sounds' 0.1 s, with the 0.2 s behind each
            del recording.samples[:3 * channels * (SOUND_FRAMES + 9600)]
        runs = sound_runs(recording)
        if [stop - start for start, stop in runs] != [SOUND_FRAMES] * 2 * len(POSITIONS):
            problems.append(f"sounds and reflections {runs[:4]}")
        sound = known_sound(SOUND_FRAMES)
        for (start, _), (back, _), at in zip(runs[0::2], runs[1::2], POSITIONS):
            gains = position_gains(at, FACINGS[listener], light)
            sides = (1.0, 1.0) if light else (gains[6], gains[7])
            if back - start != ROOM_DELAY_FRAMES:
                problems.append(f"{at}: the reflection {back - start} frames after the sound")
            problems += first_wrong(recording, start, (placed_frame(played_gains(gains, channels), x, channels) for x in sound),
                                    f"position {at}")
            problems += first_wrong(recording, back, (on_front(reflection(*sides, x), channels) for x in sound),
                                    f"position {at}, its reflection")
        check(f"{label} ({len(POSITIONS)} positions, {SOUND_FRAMES} frames of the sound and of its reflection each)", problems)


# Once the game has selected its positional processing, every gain that it moves glides in a straight line from where it is
# to its new value. It takes as long as the voice's last move is old; a voice at rest for more than GLIDE_STILL frames of
# the game or half a second takes one frame of the game, the frames between its last two commits. Either time is a block at
# the least and half a second at the most.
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


class GlidingVoice:
    """The gains of one voice (struct sound_glide). Each route has three paths, to the speakers or a bus and to the two rooms.
    A path is [the pair of gains it set out from, the pair it goes to, the frames of its glide, those rendered]"""

    def __init__(self, light):
        self.light = light
        self.paths, self.bins, self.known = {}, {}, set()       # known: the paths that the last block routed
        self.at = self.moved_at = self.committed_at = 0         # frames: after the last block, of the last move and commit
        self.pace = 0                   # the frames of the game's last frame
        self.glides = []                # each block with a move: [the glide's frames, those rendered before the next]
        self.steepest = 0.0             # the largest change of a gain from one frame to the next

    def commit(self, frame):
        """The game's commit of its deferred settings, once a frame of its own"""
        self.pace, self.committed_at = frame - self.committed_at, frame

    def start(self):
        """A sound that starts has nothing to glide from"""
        self.known = set()

    def glide_length(self, frame):
        since = frame - self.moved_at
        if since > GLIDE_MOST or self.pace and since > GLIDE_STILL * self.pace:
            since = self.pace
        return min(max(since, GLIDE_LEAST), GLIDE_MOST)

    def reached(self, path):
        """The pair of gains in the last frame rendered"""
        start, end, total, done = self.paths[path]
        back = glide_back(done - 1, total) if done else 0.0
        return tuple(glide_gain(a, b, back) for a, b in zip(start, end))

    def sounding(self, route, known):
        """Whether a route was at any level, or is still on its way"""
        return any(path in known and (any(self.paths[path][1]) or self.paths[path][3] < self.paths[path][2])
                   for path in range(3 * route, 3 * route + 3))

    def block(self, frame, frames, routes):
        """A block of the mixer's. ROUTES: (number, bin, level, {path: its pair of gains now}). Gives each path's state at the
        block's start"""
        if not self.light:
            return {path: (pair, pair, 0, 0) for _, _, _, pairs in routes for path, pair in pairs.items()}
        known = self.known if self.at == frame else set()
        begun, moved, length, routed = {}, not known, self.glide_length(frame), set()
        glides = False
        for route, b, level, pairs in routes:
            own = set(range(3 * route, 3 * route + 3))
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
        if moved or glides:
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
    """The glides of a voice that the capture proved, against those WANTED"""
    problems = [] if voice.glides == wanted else [f"the glides (frames, rendered) are {voice.glides}, not {wanted}"]
    if voice.steepest > 1 / GLIDE_LEAST:
        problems.append(f"a gain changes by {voice.steepest:.6f} of full level in one frame")
    return problems


def glide_text(voice):
    return f"{len(voice.glides)} glides, the steepest {voice.steepest * 32768:.1f} steps of 16 bits a frame" \
        if voice.glides else "no glide"


# The moves of positions_test.c, each between two work calls: "moving" goes on every second call, with "turning" the listener
# turns every fourth. "restarting" and "stopping" begin the sound anew every fourth, so the new place's gains hold from its
# first frame. "pacing" moves at the program's own uneven pace: (a call's milliseconds, whether the voice moves before it).
MOVE_STEPS, MOVE_STEP_FRAMES = 20, 960
STEPS_AFTER_RESTART = 5
TURNS = tuple(tuple(single(c) for c in facing) for facing in ((0, 0, 1), (1, 0, 0), (0, 0, -1), (-1, 0, 0), (0.6, 0, 0.8)))
REST = (20, 0)
PACE = ((REST,) * 2 + ((20, 1), REST, (20, 1), (20, 1), REST, REST, (5, 1), (5, 1), (20, 1)) + (REST,) * 7 +
        ((20, 1),) + (REST,) * 3 + ((20, 1),) + (REST,) * 29 + ((20, 1), REST, (5, 0)) + (REST,) * 25 +
        ((5, 0), (20, 1), (600, 0), (20, 1)) + (REST,) * 24 + ((5, 0), (1, 1), REST, REST))
# each move's glide there: its frames, and those rendered when the next move came or the sound ended
PACE_GLIDES = [[1920, 1920], [1920, 960], [960, 960], [2880, 240], [256, 240], [256, 256], [960, 960],
               [960, 960], [960, 960], [256, 256], [24000, 24000], [256, 256]]


def moving_calls(mode, listener, light):
    """Each work call: (its frames, the gains of the voice's place, whether the voice starts its sound before it)"""
    facing = FACINGS[listener]
    if mode == "pacing":
        at = 0
        for ms, move in PACE:
            at += move
            yield ms * 48, position_gains(POSITIONS[at % len(POSITIONS)], facing, light), False
        return
    for step in range(MOVE_STEPS + (STEPS_AFTER_RESTART if mode == "restarting" else 0)):
        if mode == "turning":
            gains = position_gains((1, 0, 2), TURNS[step // 4], light)
        else:
            each = 2 if mode == "moving" else 4
            gains = position_gains(POSITIONS[min(step, MOVE_STEPS - 1) // each], facing, light)
        yield MOVE_STEP_FRAMES, gains, mode in ("restarting", "stopping") and step % 4 == 0 and step < MOVE_STEPS


def moving_problems(recording, listener, light, mode):
    """Every frame of a voice that moves while it plays: (problems, the GlidingVoice)"""
    voice, width = GlidingVoice(light), recording.width
    calls = list(moving_calls(mode, listener, light))
    count = sum(frames for frames, _, _ in calls)
    runs = sound_runs(recording)
    if [stop - start for start, stop in runs] != [count]:
        return [f"runs of sound {runs[:4]} where one of {count} frames was played"], voice
    first, sound, at, began = runs[0][0], known_sound(count), 0, 0
    for frames, gains, starts in calls:
        if starts:
            voice.start()
            began = at if mode == "restarting" else 0
        if mode == "pacing":
            voice.commit(at)
        g = played_gains(gains, width)
        # bins 6 and 7 have the front pair of gains, 8 and 9 the rear one
        routes = [(i, b, 1.0, {3 * i: (g[6], g[7]) if b < 8 else (g[8], g[9])}) for i, b in enumerate(g)]
        for k, block in blocks(at, frames):
            states = voice.block(k, block, routes)
            rows = [side_gains(states[3 * i], b % 2, block) for i, b in enumerate(g)]
            wanted = (placed_frame(dict(zip(g, now)), sound[k + j - began], width) for j, now in enumerate(zip(*rows)))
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
            (f"six speakers, through the ten positions: {glides}", 6, True, "ahead", "moving", [[1920, 1920]] * 9),
            (f"six speakers, the same with the listener facing +X: {glides}", 6, True, "turned", "moving", [[1920, 1920]] * 9),
            (f"six speakers, the listener turning through five facings: {glides}", 6, True, "ahead", "turning",
             [[3840, 3840]] * 4),
            (f"the stereo pair, through the ten positions: {glides}", 2, True, "ahead", "moving", [[1920, 1920]] * 9),
            (f"the stereo pair, the listener turning: {glides}", 2, True, "ahead", "turning", [[3840, 3840]] * 4),
            ("six speakers without the game's selection: the gains step", 6, False, "ahead", "moving", []),
            ("six speakers, the playing voice given its sound again at a new place: that place's gains from the first frame", 6,
             True, "ahead", "restarting", []),
            ("six speakers, the voice stopped, moved and played on: the new place's gains from the first frame", 6, True,
             "ahead", "stopping", []),
            (f"six speakers, moves at an uneven pace: {paced}", 6, True, "ahead", "pacing", PACE_GLIDES),
            ("the stereo pair, moves at an uneven pace: the same on two", 2, True, "ahead", "pacing", PACE_GLIDES),
            ("six speakers without the game's selection, moves at an uneven pace: the gains step", 6, False, "ahead", "pacing",
             [])):
        recording, problems = capture_places(bench, channels, light, listener, mode)
        line = f"PACING {len(PACE)} {sum(ms for ms, _ in PACE)} {sum(move for _, move in PACE)}" if mode == "pacing" else \
            f"MOVING {MOVE_STEPS} {MOVE_STEP_FRAMES}"
        if line not in recording.lines:
            problems.append("the voice was not played so")
        found, voice = moving_problems(recording, listener, light, mode)
        problems += found or glide_problems(voice, wanted)
        check(f"{label} (every frame of the sound, every channel; {glide_text(voice)})", problems)
