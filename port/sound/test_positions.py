"""Check every sample of the sounds that routing.c places and positions_test.c plays on the test clock.
Start with positions_part for the four speaker gains, room_sends_part for the sound sent to the rooms,
moving_part for changes in gain as a sound moves, or inherited_voice_part for a sound that begins in the voice of another.
That last part checks which side sounds and that its samples are positive.
GlidingVoice models how the gains change between moves.
"""
import math

from test_reference import single
from test_runs import FRAMES_PER_MS, wrapped_product_modulo
from test_speakers import answer_problems

# A 3D voice's bins: 6 front left, 7 front right, 8 rear left, 9 rear right. Once the game has selected its positional
# processing they take the source's left and right shares (the pan) times its front and rear shares (its direction along the
# listener's forward axis), each split by equal power. On two speakers a side's front and rear come to the root of their
# squares. Without the selection all four keep the pan's two levels.
# POSITIONS are the places of the source, in the order of positions in positions_test.c. The two tables must agree.
POSITIONS = ((0, 0, 2), (-3, 0, 0), (3, 0, 0), (0, 0, -1), (-1, 0, 1), (1.5, 0, -0.5), (0, 2, 0), (1, -1, 2),
             (-2, 0.5, -3), (0, 0, 0))
SOUND_FRAMES = 100 * FRAMES_PER_MS
ROOM_GAP_FRAMES = 200 * FRAMES_PER_MS
# Label, speakers, light positional processing and listener direction for each fixed sound.
FIXED_CASES = (
    ("six speakers, the listener facing +Z", 6, True, "ahead"),
    ("six speakers, the listener turned to face +X", 6, True, "turned"),
    ("the stereo pair", 2, True, "ahead"),
    ("six speakers without the game's selection", 6, False, "ahead"),
)
UP = (0.0, 1.0, 0.0)
FACINGS = {"ahead": (0.0, 0.0, 1.0), "turned": (1.0, 0.0, 0.0)}


def known_sound(count):
    """Return the test programs' nonzero samples, alternating in sign and starting positive."""
    return [(-1 if i % 2 else 1) * (3000 + wrapped_product_modulo(i, 7919, 5000)) for i in range(count)]


def position_gains(at, forward, light):
    """Return gains for bins 6 to 9 as in routing.c.
    AT is the source position relative to the listener. FORWARD is the listener's facing direction.
    LIGHT selects the game's light four-channel positional processing.
    """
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
    """Return the four bin gains adjusted for two or six speakers.
    Both sides have the same front-to-rear ratio, so the louder side gives the stereo scale for both.
    """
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


def check_placed_sound(recording, start, at, gains, sound):
    """Compare the direct sound at one fixed position with the expected sample on every speaker."""
    channels = recording.width
    frames = (placed_frame(gains, x, channels) for x in sound)
    return first_wrong(recording, start, frames, f"position {at}")


def capture_places(bench, channels, light, listener, mode=None):
    """One capture of positions_test: the recording and the problems that every one may have"""
    arguments = ["light" if light else "plain", listener]
    if mode:
        arguments.append(mode)
    recording = bench.record("positions_test", arguments, channels)
    return recording, answer_problems(recording.lines, channels) + ([recording.said] if recording.said else [])


def positions_part(bench, check):
    """A sound at each of the positions in turn"""
    bench.program("positions_test")
    sound = known_sound(SOUND_FRAMES)
    for label, channels, light, listener in FIXED_CASES:
        if channels == 2:
            label += ", as loud at each"
        if not light:
            label += ": the four keep the pan's two levels"
        recording, problems = capture_places(bench, channels, light, listener)
        runs = sound_runs(recording)
        if [stop - start for start, stop in runs] != [SOUND_FRAMES] * len(POSITIONS):
            problems.append(f"sounds {runs}")
        for (start, _), at in zip(runs, POSITIONS):
            gains = played_gains(position_gains(at, FACINGS[listener], light), channels)
            if channels == 2 and abs((gains[6] + gains[8]) ** 2 + (gains[7] + gains[9]) ** 2 - 1) > 1e-9:
                problems.append(f"{at}: not the sound's own level")
            problems += check_placed_sound(recording, start, at, gains, sound)
        check(f"{label} ({len(POSITIONS)} positions, {SOUND_FRAMES} frames each, every channel)", problems)


# The rooms' bin 10. Where the game places a sound itself it uses the combined power of the four speakers and applies
# the sound class's reverb offset. Here the port gives the rooms a placed source at its whole level.
# Without the selection they take the mean of the pan's two sides.
# Here the first room is one reflection at full level after ROOM_DELAY_FRAMES, so what the bin took comes back by itself.
FIRST_ROOM_EFFECT = 9
ROOM_DELAY_FRAMES = 7200
ROOM_LINE = f"ROOM {FIRST_ROOM_EFFECT} {ROOM_DELAY_FRAMES}"


def reflection(left, right, x):
    """What the room gives back of the sample X, whose sides it took at two levels: its line holds single precision"""
    return round(single((left * x + right * x) / 2))


def room_sends_part(bench, check):
    bench.program("positions_test")
    whole = "the room returns each sound whole, the same at every position"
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
        runs = sound_runs(recording)
        if [stop - start for start, stop in runs] != [SOUND_FRAMES] * 2 * len(POSITIONS):
            problems.append(f"sounds and reflections {runs[:4]}")
        for (start, _), (back, _), at in zip(runs[0::2], runs[1::2], POSITIONS):
            bins = position_gains(at, FACINGS[listener], light)
            sides = (1.0, 1.0) if light else (bins[6], bins[7])
            gains = played_gains(bins, channels)
            if back - start != ROOM_DELAY_FRAMES:
                problems.append(f"{at}: the reflection {back - start} frames after the sound")
            problems += check_placed_sound(recording, start, at, gains, sound)
            problems += first_wrong(recording, back, (on_front(reflection(*sides, x), channels) for x in sound),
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
# each move's glide there: its frames, and those rendered when the next move came or the sound ended
PACE_GLIDES = [[1920, 1920], [1920, 960], [960, 960], [2880, 240], [256, 240], [256, 256], [960, 960],
               [960, 960], [960, 960], [256, 256], [24000, 24000], [256, 256]]


def moving_calls(mode, listener, light):
    """Each work call with sound: (its frames, the gains of the voice's place, whether to reset the glide before it)"""
    facing = FACINGS[listener]
    if mode == "pacing":
        at = 0
        for ms, move in PACE:
            at += move
            yield ms * FRAMES_PER_MS, position_gains(POSITIONS[at % len(POSITIONS)], facing, light), False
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
        routes = [(i, b, 1.0, {direct_path(i): (g[6], g[7]) if b < 8 else (g[8], g[9])}) for i, b in enumerate(g)]
        for k, block in blocks(at, frames):
            states = voice.block(k, block, routes)
            rows = [side_gains(states[direct_path(i)], b % 2, block) for i, b in enumerate(g)]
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


def inherited_voice_problems(recording):
    """The second sound of "inherited" is at the left alone. In the 10 ms (480 frames) before it the first one still sounds at
    the right."""
    start = next((int(line.split()[1]) for line in recording.lines if line.startswith("START ")), None)
    if start is None:
        return ["no second sound"]
    before = [recording.frame(i) for i in range(start - 480, start)]
    frames = [recording.frame(i) for i in range(start, start + SOUND_FRAMES)]
    problems = [] if all(left == 0 and right > 0 for left, right in before) else ["the first sound does not die away at the right"]
    wrong = next((i for i, (left, right) in enumerate(frames) if right or left <= 0), None)
    return problems + ([] if wrong is None else [f"frame {wrong} of the second sound is {frames[wrong]}"])


def inherited_voice_part(bench, check):
    """A sound in the voice of another one that has ended"""
    bench.program("positions_test")
    recording, problems = capture_places(bench, 2, True, "ahead", "inherited")
    check("a sound that takes over a voice behind a wall: its own place from the first frame, no way from the old sound's",
          problems + inherited_voice_problems(recording))
