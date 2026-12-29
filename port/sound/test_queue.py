"""Check how the queue in host_output.c delivers the mixer's frames to the host.
Start with minute_runs for the long tests on the PC clock. test_outputs.py also runs the shorter cases.
A judge takes an OutputRun and the output's name and returns a label and a list of problems.
For tests on the clock that follow_test.c controls, start with FOLLOW_CASES and follow_check.
"""
import collections
from functools import partial
import re

from test_runs import (
    LONGEST_HOLD_UP_US, OUTPUT_RESERVE_US, first_difference, hold_up_problems, hold_up_text, numbered)

# host_output.h: the most one host write takes
HOST_WRITE_FRAMES = 480
MINUTE_FRAMES = 60 * 48000

# The queue's lead is how far the host plays behind the mixer: half of what the queue can hold (host_output.c). The host's
# reserve is the sound that it keeps ready itself. It is dry when it has nothing left to play.
#
# A host held up in one write for longer than its reserve lasts, while the mixer goes on. The queue's lead, 1.5 s, is
# longer. Every frame reaches the host in order. One dry spell follows the hold. Other short gaps are allowed.
# The stand-in has most of its reserve after at least one of the ten writes before that spell.
HELD_HOST_MS = 1000
HELD_HOST_FRAMES = 124800
HELD_HOST = (["passes", HELD_HOST_FRAMES, "20"],
             {"HALO2_PORT_SOUND_QUEUE_MS": "3000", "SOUND_STAND_IN_HOLD": f"15:{HELD_HOST_MS}"})
IN_HAND_SHARE = 0.6
# The same for less than the reserve, through the default queue, as a PC whose processors all draw does it.
# A short dry spell is allowed if nearly a full reserve has passed since the previous write.
RESERVE_SLACK_US = 5000
SHORT_HOLD_MS = 70
SHORT_HOLD_FRAMES = 96000
SHORT_HOLD = (["passes", SHORT_HOLD_FRAMES, "10"], {"SOUND_STAND_IN_HOLD": f"60:{SHORT_HOLD_MS}"})

# A shorter queue than the default, for a sound that is heard sooner. The host starts with the 40 ms that the queue
# keeps ahead then, and not with all the 100 ms that it can hold.
SHORT_QUEUE_MS = 80
SHORT_QUEUE_BEHIND_MS = (35, 75)
SHORT_QUEUE = (["steps", "open", "write:4000", "behind", "close"], {"HALO2_PORT_SOUND_QUEUE_MS": str(SHORT_QUEUE_MS)})

# A stream with a callback and changing pitch can give the mixer pieces of 32 frames.
# Here they arrive over most of the 10 ms. The host
# gets whole periods all the same: Windows' keeps ten writes, however short they are.
SMALL_PIECES_FRAMES = 480000
SMALL_PIECES = (["pieces", "32", "passes", SMALL_PIECES_FRAMES, "10", "9"], {})

# A pause of the mixer that is a second longer than the queue's lead of 2 s, and shorter ones behind it, each pass spread
# over 200 ms as the mixer takes a while to render a long one. The host is dry once, for about that second: the queue has to
# end its hold as soon as a lead's worth of frames is in. It is then as far behind as the pause was, so the shorter ones
# leave no gap.
LONG_PAUSE_FRAMES = 456000
LONG_PAUSE_FIRST_FRAMES = 24000
LONG_PAUSE_MOST_US = 1500000
LONG_PAUSE = (["passes", LONG_PAUSE_FRAMES, "500,3000,500,2500,500,2500", "200"], {"HALO2_PORT_SOUND_QUEUE_MS": "4000"})

# A game whose frames come slower than one a second, each with everything since the last one at once. Through a queue whose
# lead is longer than every pass a minute of it reaches the host whole; the default queue runs dry at each pass.
SLOW_PASSES_MS = "1250,1700,1100,1450,1350"
SLOW_QUEUE_MS = "4000"
DEFAULT_QUEUE_FRAMES = 15 * 48000

# A device whose clock is DRIFT_PPM off the PC's (real cards: tens, at most a few thousand). The queue follows it: single
# frames are repeated for a fast one and left out for a slow one. A busy machine can also cause drops.
# Following usually starts about 20 s in. The test allows FOLLOW_AGAIN_FRAMES at the start and after each dry spell
# or skip. It requires DRIFT_LEAST_SHARE of the remaining drift, allowing for time a fast device spends dry.
# Not followed (HALO2_PORT_SOUND_FOLLOW=0), a fast device runs dry and a
# slow one has the oldest frames skipped once its queue is full.
DRIFT_PPM = 3000
DRIFT = ["passes", MINUTE_FRAMES, "10"]
DRIFT_LEAST_SHARE = 0.5
DRIFT_SPARE_FRAMES = 1000
FOLLOW_AGAIN_FRAMES = 25 * 48000
FULL_IN_A_MINUTE_MS = "100"     # a queue that a slow device fills within the minute
# The wave device takes the whole default lead, so a fast one's drift would come out of its own reserve. Through this much
# the queue has a part of its own for it.
DRIFT_WINDOWS_QUEUE_MS = "400"
# The queue's limits. In the longest a minute's drift stays inside the lead, so every frame goes as it was made. The
# shortest leaves the host's own reserve to hold the level; a slow device is followed through it. (A fast one runs dry now
# and then, which gives the level back, so there is nothing to follow.)
LONGEST_QUEUE_MS = "10000"
SHORTEST_QUEUE_MS = "40"
SHORTEST_QUEUE_PPM = -1000

# The setting HALO2_PORT_SOUND_QUEUE_MS at, past and beside its limits: (its text, the queue it gives). A second of frames
# comes at once while the host's first write is held, so what is kept is what the queue has room for.
QUEUE_LIMITS_MS = (40, 10000)
QUEUE_DEFAULT_MS = 200
QUEUE_SETTINGS = (("40", 40), ("10000", 10000), ("39", 40), ("99999999999", 10000), ("lots", QUEUE_DEFAULT_MS),
                  ("-20", QUEUE_DEFAULT_MS), ("250ms", QUEUE_DEFAULT_MS))
SETTING_FRAMES = 48000


def sent_in_order(run, count):
    """Return an empty list if the host took all COUNT numbered frames once each in order.
    Otherwise report the frame count and the first difference.
    """
    wanted = numbered(count)
    if run.data == wanted:
        return []
    return [f"{len(run.data) // 4} frames taken of {count}, the first wrong one {first_difference(run.data, wanted)}"]


def frame_steps(numbers):
    """Return differences between consecutive frame numbers, with zero for a repeated frame."""
    return [b - a for a, b in zip(numbers, numbers[1:])]


def newest_kept(run, kind, total):
    """Return problems with frame order, the last frame or the reported number of drops.
    An empty list means the frame numbers increase, the newest frame arrives and the counts add up.
    """
    numbers, dropped, problems = run.numbers(), run.counts(kind)[1], []
    if any(b <= a for a, b in zip(numbers, numbers[1:])) or numbers[-1:] != [total - 1]:
        problems.append("frames out of order or the newest missing")
    if len(numbers) + dropped != total:
        problems.append(f"{len(numbers)} taken + {dropped} dropped != {total}")
    return problems


def reported(run, kind):
    """Return an empty list if the output reports only underrun counts with zero dropped frames, or says nothing.
    Otherwise return its messages as one problem.
    """
    return ["said " + " | ".join(run.stderr)] if run.has_unexpected_messages(kind) else []


def slow_host(run, kind):
    """A host four times too slow: the oldest frames give way, and the mixer's writes stay short"""
    dropped = run.counts(kind)[1]
    return (f"{kind}: a slow host ({dropped} of 24000 frames dropped, {run.write_text()})",
            newest_kept(run, kind, 24000) + run.write_problems() + ([] if dropped else ["no frames dropped"]))


def held_host(run, kind):
    """Checks that every frame reaches the host in order when a write stalls longer than the host's reserve lasts.
    Allows zero reported underruns for PulseAudio and requires at least one for the other outputs."""
    spells = run.spells(kind)
    held = [spell for spell in spells if spell[2] >= HELD_HOST_MS * 1000]
    others = [spell for spell in spells if spell not in held]
    problems = sent_in_order(run, HELD_HOST_FRAMES) + reported(run, kind) + run.write_problems() + hold_up_problems(others)
    if sum(call.startswith("hold ") for call in run.calls) != 1:
        problems.append("the host was not held once")
    if len(held) != 1 or held[0][3] < IN_HAND_SHARE * OUTPUT_RESERVE_US:
        problems.append(f"dry spells (us, frames, since the write before, in hand): {spells[:5]}")
    underruns = run.counts(kind)[0]
    if not (0 if kind == "pulse" else 1) <= underruns <= len(spells):
        problems.append(f"{underruns} underruns for {len(spells)} dry spells")
    spell = held[0] if held else (0, 0, 0, 0)
    return (f"{kind}: the host held {HELD_HOST_MS} ms in a write ({HELD_HOST_FRAMES} frames in order, {run.write_text()}, "
            f"dry for {spell[0] // 1000} ms with {spell[3] // 1000} ms in hand, {hold_up_text(others)} beside it)", problems)


def short_hold(run, kind):
    """Check that the default queue delivers every frame in order through a brief stall in a host write.
    Allow a dry spell only if nearly a full reserve or more has passed since the previous write."""
    spells = run.spells(kind)
    early = [spell for spell in spells if spell[2] < OUTPUT_RESERVE_US - RESERVE_SLACK_US]
    problems = sent_in_order(run, SHORT_HOLD_FRAMES) + hold_up_problems([spell for spell in spells if spell not in early])
    if sum(call.startswith("hold ") for call in run.calls) != 1:
        problems.append("the host was not held once")
    if early:
        problems.append(f"dry spells (us, frames, since the write before, in hand): {early[:5]}")
    return (f"{kind}: the host held {SHORT_HOLD_MS} ms in a write through the default queue ({SHORT_HOLD_FRAMES} frames in "
            f"order, {hold_up_text(spells)})", problems)


def short_queue(run, kind):
    """How far behind the mixer a shorter queue plays"""
    delay, (least, most) = run.number("BEHIND") / 48, SHORT_QUEUE_BEHIND_MS
    return (f"{kind}: a queue of {SHORT_QUEUE_MS} ms is heard sooner than the default's "
            f"({delay:.0f} ms behind the mixer)",
            [] if least <= delay <= most else [f"not {least} to {most}"])


def small_pieces(run, kind):
    """SMALL_PIECES: every write a whole period, but for the last"""
    spells = run.spells(kind)
    least = next((line.split()[1:] for line in run.calls if line.startswith("least ")), ["0", "0"])
    problems = sent_in_order(run, SMALL_PIECES_FRAMES) + hold_up_problems(spells)
    if int(least[1]) != HOST_WRITE_FRAMES:
        problems.append(f"a write of {least[1]} frames")
    return (f"{kind}: ten seconds in pieces of 32 frames reach the host in whole periods ({hold_up_text(spells)}, never less "
            f"than {int(least[0]) // 1000} ms in hand)", problems)


def split_dry_spells(spells):
    """Separate long gaps from shorter ones that a busy host can explain."""
    long_ones, others = [], []
    for spell in spells:
        if spell[0] >= LONGEST_HOLD_UP_US:
            long_ones.append(spell)
        else:
            others.append(spell)
    return long_ones, others


def long_pause(run, kind):
    """LONG_PAUSE: one long dry spell, behind the first pass (give or take what its pass came late or early by)"""
    spells = run.spells(kind)
    long_ones, others = split_dry_spells(spells)
    problems = sent_in_order(run, LONG_PAUSE_FRAMES) + reported(run, kind) + run.write_problems() + hold_up_problems(others)
    if len(long_ones) != 1 or long_ones[0][0] >= LONG_PAUSE_MOST_US or \
            not LONG_PAUSE_FIRST_FRAMES * 9 // 10 <= long_ones[0][1] < 2 * LONG_PAUSE_FIRST_FRAMES:
        problems.append(f"dry spells (us, frames, since the write before, in hand): {spells[:5]}")
    gap = long_ones[0][0] // 1000 if long_ones else 0
    return (f"{kind}: a pause a second longer than the lead ({LONG_PAUSE_FRAMES} frames in order, dry for {gap} ms, then "
            f"{hold_up_text(others)}, {run.write_text()})", problems)


def slow_passes(run, kind, calls):
    """A minute of slow passes through the long queue. CALLS: those of the output, with the frames it took in the last"""
    spells = run.spells(kind)
    problems = sent_in_order(run, MINUTE_FRAMES) + hold_up_problems(spells) + run.pace_problems() + \
        run.write_problems(a_thousand=True)
    if run.stderr and not spells or run.has_unexpected_messages(kind):
        problems.append("said " + " | ".join(run.stderr))
    if run.plain_calls() != [call.format(MINUTE_FRAMES) for call in calls]:
        problems.append(f"calls {run.plain_calls()}")
    if kind == "windows" and (run.calls[1:2] != ["pause"] or run.calls.count("restart") != run.calls.count("pause")):
        problems.append("the device was not held paused until it had its blocks: " + " ".join(run.calls[:4]))
    late = [int(line.split()[1]) for line in run.calls if line.startswith("late ")]
    return (f"{kind}: a minute at {run.number('PASSES') / 60:.2f} passes a second through a {SLOW_QUEUE_MS} ms queue "
            f"({MINUTE_FRAMES} frames, {hold_up_text(spells)}" +
            (f", the stand-in's own thread late up to {max(late) // 1000} ms" if late else "") + f", {run.write_text()})",
            problems)


def default_queue(run, kind):
    """Check that the default queue runs dry between slow passes and keeps the newest frames.
    Require at least PASSES minus two long gaps. The output must report at least as many underruns
    as long gaps and at most as many as all gaps. It can miss short gaps while its own thread waits
    for time on a busy machine."""
    spells, passes = run.spells(kind), run.number("PASSES")
    long_ones, others = split_dry_spells(spells)
    underruns, dropped = run.counts(kind)
    problems = newest_kept(run, kind, DEFAULT_QUEUE_FRAMES) + hold_up_problems(others)
    if len(long_ones) < passes - 2 or not len(long_ones) <= underruns <= len(spells):
        problems.append(f"{underruns} underruns, {len(spells)} dry spells, {len(long_ones)} of them long, in {passes} passes")
    return (f"{kind}: the same passes through the default queue ({underruns} underruns in {passes} passes, {len(spells)} dry "
            f"spells, {dropped} of {DEFAULT_QUEUE_FRAMES} frames dropped)", problems)


class Drifted:
    """What became of a minute of numbered frames on a device that is off the PC's clock"""

    def __init__(self, run, kind, ppm):
        numbers = run.numbers()
        steps = frame_steps(numbers)
        self.steps = collections.Counter(steps)
        self.repeated, self.left_out = self.steps[0], self.steps[2]
        self.skips = [(at, numbers[at]) for at, step in enumerate(steps) if step > 2]  # index and frame before each skip
        self.skipped = sum((step - 1) * count for step, count in self.steps.items() if step > 2)
        self.taken, self.drift = len(numbers), abs(ppm) * MINUTE_FRAMES // 1000000
        self.spells = run.spells(kind)
        self.dry_frames = sum(spell[0] for spell in self.spells) * 48 // 1000
        self.underruns, self.dropped = run.counts(kind)
        told = [re.fullmatch(rf"sound: {kind} output: followed the device's clock: (\d+) frames left out, (\d+) repeated",
                             line) for line in run.stderr]
        self.told = [tuple(map(int, match.groups())) for match in told if match]
        self.other_lines = [line for line, match in zip(run.stderr, told) if not match]
        self.problems = hold_up_problems(self.spells)
        if numbers[:1] != [0] or numbers[-1:] != [MINUTE_FRAMES - 1]:
            self.problems.append(f"{len(numbers)} frames, from {numbers[:1]} to {numbers[-1:]}")
        self.way = f"a device {abs(ppm)} parts in a million {'fast' if ppm > 0 else 'slow'}"

    def step_text(self):
        return f"steps between frames {sorted(self.steps.items())[:6]}"

    def check_lines(self, kind, excused):
        """Check the log lines other than the report of clock corrections.
        Allow only counts of underruns and dropped frames. Allow drops only when EXCUSED is true.
        Without that exception, even a count line requires a dry spell."""
        counts = rf"sound: {kind} output: \d+ underruns, {self.dropped if excused else 0} frames dropped"
        if (self.dropped or self.other_lines and not self.spells) and not excused or \
                any(not re.fullmatch(counts, line) for line in self.other_lines):
            self.problems.append("said " + " | ".join(self.other_lines))

    def check_told(self):
        """Check that the output reports the frames left out and repeated in the recording.
        Expect one report if either count is nonzero and none otherwise."""
        changed = self.left_out, self.repeated
        if self.told != ([changed] if any(changed) else []):
            self.problems.append(f"said {self.told}, not {changed}")


def drift_owed(ppm, seen):
    """Return the minimum number of frames the queue must repeat or leave out for drift at PPM.
    Allow FOLLOW_AGAIN_FRAMES at the start and after each dry spell or skip before counting drift.
    A fast device stops gaining time while dry, so subtract the accumulated dry time from each
    later interval's drift. Require DRIFT_LEAST_SHARE of the remaining drift.
    """
    breaks = sorted([(spell[1], spell[0] * 48 // 1000 if ppm > 0 else 0) for spell in seen.spells] +
                    [(at, 0) for at, _ in seen.skips] + [(seen.taken, 0)])
    owed = start = given_back = 0
    for at, dry in breaks:
        owed += max(0, (at - start - FOLLOW_AGAIN_FRAMES) * abs(ppm) / 1000000 - given_back)
        start = at
        given_back += dry
    return DRIFT_LEAST_SHARE * owed


def followed(run, kind, ppm):
    """Check that the queue repeats frames for a fast device and leaves frames out for a slow one.
    A busy machine can also cause skips. Accept them only if they account for all reported drops
    and the device runs dry or a slow device still gets the minimum clock correction.
    A slow device can skip frames without running dry because its queue holds more than its lead."""
    seen = Drifted(run, kind, ppm)
    changed, other = (seen.repeated, seen.left_out) if ppm > 0 else (seen.left_out, seen.repeated)
    owed = drift_owed(ppm, seen)
    excused = bool(seen.dropped and seen.skipped == seen.dropped and (seen.spells or ppm < 0 and changed >= owed))
    if min(seen.steps) < 0 or seen.skipped and not excused or other and not seen.spells:
        seen.problems.append(seen.step_text())
    made_up = changed - other + (-seen.skipped if ppm > 0 else seen.skipped)
    if changed < owed or made_up > seen.drift + DRIFT_SPARE_FRAMES + (0 if ppm > 0 else seen.dry_frames):
        seen.problems.append(f"{seen.repeated} frames repeated, {seen.left_out} left out, {seen.skipped} skipped and "
                             f"{seen.dry_frames} frames' time dry for a drift of {seen.drift} ({owed:.0f} owed at least)")
    seen.check_told()
    seen.check_lines(kind, excused)
    return (f"{kind}: {seen.way}, followed ({changed} of a drift of {seen.drift} frames "
            f"{'repeated' if ppm > 0 else 'left out'}" + (f", {seen.skipped} skipped at a hold-up" if seen.skipped else "") +
            f", {hold_up_text(seen.spells)})", seen.problems)


def not_followed(run, kind, ppm):
    """The same device with the following off"""
    seen = Drifted(run, kind, ppm)
    problems = ["followed"] if seen.told else []
    if min(seen.steps) <= 0:
        problems.append("frames out of order")
    if ppm > 0 and not (seen.underruns and seen.spells):
        problems.append(f"no dry spell ({seen.underruns} underruns, {len(seen.spells)} seen)")
    if ppm < 0 and not seen.dropped:
        problems.append("nothing skipped")
    return (f"{kind}: the same device, not followed ({seen.underruns} underruns, {seen.dropped} frames dropped, "
            f"{len(seen.spells)} dry spells)", problems)


def longest_queue(run, kind, ppm):
    """A minute's drift through the longest queue"""
    seen = Drifted(run, kind, ppm)
    if set(seen.steps) != {1} or seen.told:
        seen.problems.append(f"{seen.step_text()}, said {seen.told}")
    seen.check_lines(kind, False)
    return (f"{kind}: the longest queue ({LONGEST_QUEUE_MS} ms), {seen.way}: every frame as made, the {seen.drift} frames of "
            f"drift inside the lead ({hold_up_text(seen.spells)})", seen.problems)


def shortest_queue(run, kind, ppm):
    """Check how the shortest queue corrects for a slow device.
    The queue has almost used up its spare 20 ms when it starts following the device's clock.
    A delayed thread can then cause the queue to skip its oldest frames. Allow skips only if the
    device runs dry and the skipped frames account for all reported drops. After the last skip,
    allow FOLLOW_AGAIN_FRAMES before counting the drift that still needs correction."""
    seen = Drifted(run, kind, ppm)
    excused = bool(seen.dropped and seen.spells and seen.skipped == seen.dropped)
    if any(step not in (1, 2) and not (excused and step > 2) for step in seen.steps):
        seen.problems.append(seen.step_text())
    owed, skipped, spare = seen.drift, 0, DRIFT_SPARE_FRAMES
    if excused:
        owed = owed * max(0, MINUTE_FRAMES - seen.skips[-1][1] - FOLLOW_AGAIN_FRAMES) // MINUTE_FRAMES
        skipped, spare = seen.skipped, spare + seen.dry_frames
    if not DRIFT_LEAST_SHARE * owed <= seen.left_out <= seen.drift + spare - skipped:
        seen.problems.append(f"{seen.left_out} frames left out for a drift of {seen.drift}, {owed} of it owed")
    seen.check_told()
    seen.check_lines(kind, excused)
    return (f"{kind}: the shortest queue ({SHORTEST_QUEUE_MS} ms), {seen.way}, followed ({seen.left_out} of a drift of "
            f"{seen.drift} frames left out" + (f", {skipped} skipped at a hold-up" if excused else "") +
            f", {hold_up_text(seen.spells)})", seen.problems)


def queue_setting(run, kind, text, ms):
    """Check how long a queue the setting TEXT gives, and that a setting out of its limits is said once.
    A second of frames comes at once. At least the lead of a queue of MS is kept, or all the frames if fewer arrive.
    At most the whole queue and the one write that is held are kept.
    """
    problems = newest_kept(run, kind, SETTING_FRAMES)
    told = [f"sound: HALO2_PORT_SOUND_QUEUE_MS={text} is not a whole number of milliseconds from {QUEUE_LIMITS_MS[0]} to "
            f"{QUEUE_LIMITS_MS[1]}, using {ms}"] if text != str(ms) else []
    underruns, dropped = run.counts(kind)
    counts = [f"sound: {kind} output: {underruns} underruns, {dropped} frames dropped"] if underruns or dropped else []
    if run.stderr != told + counts:
        problems.append("said " + " | ".join(run.stderr))
    kept = len(run.data) // 4
    if not min(ms * 48 // 2, SETTING_FRAMES) <= kept <= min(ms * 48 + HOST_WRITE_FRAMES, SETTING_FRAMES):
        problems.append(f"{kept} frames kept")
    return f"{kind}: the setting {text!r} is {ms} ms ({kept} of {SETTING_FRAMES} frames kept{', said once' if told else ''})", problems


def minute_runs(kind, calls):
    """The long runs through one output's queue: (arguments, settings, judge). CALLS: as slow_passes has them"""
    def drift(ppm, judge, queue_ms=None, **settings):
        if queue_ms:
            settings["HALO2_PORT_SOUND_QUEUE_MS"] = queue_ms
        return DRIFT, dict(settings, SOUND_STAND_IN_PPM=str(ppm)), partial(judge, ppm=ppm)
    runs = [(["passes", MINUTE_FRAMES, SLOW_PASSES_MS], {"HALO2_PORT_SOUND_QUEUE_MS": SLOW_QUEUE_MS},
             partial(slow_passes, calls=calls)),
            (["passes", DEFAULT_QUEUE_FRAMES, SLOW_PASSES_MS], {}, default_queue), (*LONG_PAUSE, long_pause),
            (*SMALL_PIECES, small_pieces), (*SHORT_QUEUE, short_queue)]
    wide = DRIFT_WINDOWS_QUEUE_MS if kind == "windows" else None
    runs += [drift(ppm, followed, wide) for ppm in (DRIFT_PPM, -DRIFT_PPM)]
    if kind == "alsa":
        runs += [drift(DRIFT_PPM, not_followed, HALO2_PORT_SOUND_FOLLOW="0"),
                 drift(-DRIFT_PPM, not_followed, FULL_IN_A_MINUTE_MS, HALO2_PORT_SOUND_FOLLOW="0")]
    if kind != "windows":
        runs += [drift(DRIFT_PPM if kind == "alsa" else -DRIFT_PPM, longest_queue, LONGEST_QUEUE_MS),
                 drift(SHORTEST_QUEUE_PPM, shortest_queue, SHORTEST_QUEUE_MS)]
    return runs


# The cases of follow_test.c, which counts in samples how the queue follows a device's clock. Its own clock moves on
# when the queue's thread sleeps or waits for frames. In the "asleep" case the thread also advances it during a write.
# An hour passes in seconds and gives the same counts on any machine. With following on,
# all the drift is made up but for what the level moves by before it is held, less than the lead.
# A case gives the parts in a million that the device is fast (slow below 0), the seconds, whether the queue follows ("on" or
# "off"), and what happens meanwhile, or None:
#   "from:ms:until"          between these two seconds another device plays, MS later
#   "asleep:from"            the PC sleeps for an hour in the middle of a write
#   "stands:from:ms[:more]"  the device stands still for MS, and says for MORE ms after that that it holds nothing
FOLLOW_SECONDS = 3600
FOLLOW_CASES = tuple((ppm, FOLLOW_SECONDS, mode, None) for ppm, mode in (
    (DRIFT_PPM, "on"), (-DRIFT_PPM, "on"), (0, "on"), (DRIFT_PPM, "off"), (-DRIFT_PPM, "off"))) + (
    (0, 120, "on", "asleep:60"), (0, 60, "on", "stands:3:1500"), (0, 60, "on", "stands:30:1500"),
    (0, 60, "on", "stands:30:1500:800"),
    (0, 120, "on", "stands:2:150"), (0, 120, "on", "stands:30:150"),
    (0, 120, "on", "20:180:70"), (0, 120, "on", "22:300:73"), (0, 120, "on", "20:40:70"),
    (1000, 300, "on", "60:180:200"), (-1000, 300, "on", "60:180:200"),
    (DRIFT_PPM, 300, "on", "60:180:200"), (-DRIFT_PPM, 300, "on", "62:180:203"))
FOLLOW_LEAD = QUEUE_DEFAULT_MS * 48 // 2
# the most the queue's answer to "how far behind the mixer does the host play" may be off, in frames
FOLLOW_BEHIND = 240


def follow_check(ppm, seconds, mode, change, text):
    """Check one clock test and return its label and a list of problems.
    Read the playback delay and its largest measurement error from BEHIND.
    Use FOLLOW to account for the frames and check how the queue handles drift or a stalled device.
    """
    found = re.search(r"^BEHIND (\d+) (\d+) (\d+) (\d+)\nFOLLOW (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)$", text, re.M)
    if not found:
        return f"followed by the count, {ppm} {mode}", ["no FOLLOW line: " + text[-300:]]
    off, least, most, last, brought, taken, left_out, repeated, dropped, dry = map(int, found.groups())
    drift = abs(ppm) * brought // 1000000
    changed, other = (repeated, left_out) if ppm > 0 else (left_out, repeated)
    stands = change.split(":")[1:] if change and change.startswith("stands:") else None
    if stands:
        # what came meanwhile gives way or is left out bit by bit, but for a quarter of the lead at most
        gone, came = dropped + left_out, int(stands[1]) * 48
        good = not (repeated or dry) and off <= FOLLOW_BEHIND and last <= FOLLOW_LEAD * 5 // 4 and \
            abs(gone - came) <= FOLLOW_LEAD // 4
    elif mode == "off":
        good = not changed and not other and (dry if ppm > 0 else dropped)
    else:
        good = not (other or dropped or dry) and off <= FOLLOW_BEHIND and \
            (drift - FOLLOW_LEAD < changed <= drift if ppm else not changed)
    good = good and brought == seconds * 48000 and \
        0 <= brought + repeated - left_out - dropped - taken <= 2 * FOLLOW_LEAD
    device = f"a device {abs(ppm)} parts in a million {'fast' if ppm > 0 else 'slow'}" if ppm else "a device on the clock"
    if change and change.startswith("asleep:"):
        device += f", the PC asleep for an hour from {change[7:]} s on"
    elif stands:
        device += f", which stands still for {stands[1]} ms from {stands[0]} s on"
        device += f" and says for {stands[2]} ms more that it holds nothing" if stands[2:] else ""
    elif change:
        start, ms, end = change.split(":")
        device += f", from {start} to {end} s one that plays {ms} ms later"
    if mode == "off":
        device += ", not followed"
    return (f"{seconds} s counted in samples, {device} ({taken} frames taken of {brought}, a drift of {drift}: {left_out} left "
            f"out, {repeated} repeated, {dropped} dropped, dry {dry} times; heard {least / 48:.0f} to {most / 48:.0f} ms behind "
            f"the mixer, {last / 48:.0f} at the end, told within {off / 48:.1f} ms)", [] if good else ["not as it must be"])
