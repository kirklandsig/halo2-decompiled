"""Test what happens when a sound host stops answering, fails or loses its device.
Start with failing_host_runs for scripted calls and lost_device_runs for playback across a device loss.
Each case supplies arguments, settings and a judge. outputs_test.c explains the arguments: its modes, such as passes, and
the steps, such as write:MS. outputs_test_host.h explains the settings that begin with SOUND_STAND_IN_, which
failing_host_runs writes without that beginning. Cases from auto_waits_runs also name the output
that becomes available. The judge takes the completed run and the output name and returns a label
and a list of problems. test_outputs.py starts the runs and calls the judges.
"""
from functools import partial
import re

from test_queue import HOST_WRITE_FRAMES, QUEUE_DEFAULT_MS, frame_steps
from test_reference import PLUG_IN
from test_runs import FRAMES_PER_MS, FRAMES_PER_SECOND, OUTPUT_RESERVE_US, hold_up_problems
from test_speakers import SERVER_SILENT

# Every call into a host's library is made on the outputs' own thread, and the game waits for it only so long:
# HOST_PATIENCE_MS for the question and the open together, HOST_GRACE_MS and the sound still to play for the close. A busy
# machine may add HOST_LATE_MS.
HOST_PATIENCE_MS = 5000
HOST_GRACE_MS = 3000
HOST_LATE_MS = 3000
# queue_close adds the queued sound and the host's reserve to the grace time.
# A stalled write can leave the whole queue full. Allow less when only the final drain stalls.
DRAIN_ALLOWANCE_MS = 250
HELD_WRITE_ALLOWANCE_MS = QUEUE_DEFAULT_MS + OUTPUT_RESERVE_US // 1000
NAP_MS = 500
BEFORE_SECOND_WRITE_FRAMES = FRAMES_PER_SECOND
MIN_STEP_FRAMES = FRAMES_PER_SECOND
MIN_RECOVERED_FRAMES = FRAMES_PER_SECOND // 4
WRITES_BEFORE_FAILURE = 100
WRITES_BEFORE_HOLD, HOLD_MS = 20, 9000
HOLD_NEXT_WRITE = f"{WRITES_BEFORE_HOLD}:{HOLD_MS}"
SIX_SPEAKERS = {"alsa": "6-6/3,4,7,8,5,6", "pulse": "1,2,3,7,5,6", "windows": "6:3f"}
OPENS_LATE = f"open:{HOST_PATIENCE_MS + 2000}"
ASKED_LATE = f"ask:{HOST_PATIENCE_MS + 2000},open:4000"

UNANSWERED = "sound: no answer from the sound host, using silence. Start the game again; if it stays silent, restart the PC"
UNANSWERED_YET = "sound: no answer from the sound host yet, silence until it opens"


def lost_line(kind):
    return f"sound: {kind} output: no sound device now, silence until one opens" + PLUG_IN


def found_line(kind):
    return f"sound: {kind} output: a sound device opened, playing on it"


def left_behind(kind):
    return f"sound: {kind} output did not finish, left behind"


class Steps:
    """What came of the steps of outputs_test, and what is wrong with it"""

    def __init__(self, run, kind):
        lines = [line.split() for line in run.stdout]
        self.run, self.kind, self.numbers, self.problems = run, kind, run.numbers(), []
        self.opens = [(line[2] == "1", int(line[3]), line[4]) for line in lines if line[0] == "OPEN"]   # (open, ms, channels)
        self.closes = [int(line[2]) for line in lines if line[0] == "CLOSE"]
        self.wrote = [(int(line[2]), int(line[3]), line[4] == "1") for line in lines if line[0] == "WROTE"]
        self.channels_after_sleep = [line[2] for line in lines if line[0] == "SLEPT"]
        self.dropped = run.counts(kind)[1]
        self.said = [line for line in run.stderr
                     if not re.fullmatch(rf"sound: {kind} output: \d+ underruns, \d+ frames dropped", line)]
        self.steps = frame_steps(self.numbers)
        if any(step <= 0 for step in self.steps):
            self.problems.append("frames out of order")

    def expect(self, what, found, wanted):
        if found != wanted:
            self.problems.append(f"{what}: {str(found)[:200]}, not {str(wanted)[:200]}")

    def expect_opens(self, *wanted):
        self.expect("opened", [opened for opened, _, _ in self.opens], list(wanted))

    def expect_active_writes(self):
        """Check that the output opened and stayed active through both writes."""
        active = [on for _, _, on in self.wrote]
        self.expect("opened, then active", [self.opens[0][0], *active], [True, True, True])

    def within(self, what, ms, least, most):
        if not least <= ms <= most + HOST_LATE_MS:
            self.problems.append(f"{what} took {ms} ms, not {least} to {most + HOST_LATE_MS}")

    def plays_to(self, past_last, first=0, whole=False):
        """Record a problem if playback starts before FIRST or fails to end at PAST_LAST - 1.
        If WHOLE is true, also require consecutive frame numbers from the first frame taken to the last.
        """
        if self.numbers[-1:] != [past_last - 1] or self.numbers[0] < first or whole and set(self.steps) != {1}:
            self.problems.append(f"{len(self.numbers)} frames, from {self.numbers[:1]} to {self.numbers[-1:]} of {past_last}, "
                                 f"steps {sorted(set(self.steps))[:4]}")

    def plays_through_second_write(self, whole=False):
        """Check playback through the second write, allowing up to one second of earlier frames."""
        first, past_last, _ = self.wrote[1]
        self.plays_to(past_last, first=first - BEFORE_SECOND_WRITE_FRAMES, whole=whole)


def last_sound_hangs(s):
    s.expect("said", s.said, [left_behind(s.kind)])
    s.expect_opens(True)
    s.within("the close", s.closes[0], HOST_GRACE_MS, HOST_GRACE_MS + DRAIN_ALLOWANCE_MS)
    return f"the last sound's wait never ends: the close came back after {s.closes[0]} ms"


def opens_late(s):
    """Check that playback resumes in stereo after the host opens late.
    The host reports six speakers before it stalls. The game chooses stereo when its wait ends
    and keeps that choice when the host responds.
    """
    s.expect("said", s.said, [UNANSWERED_YET, found_line(s.kind)])
    s.expect("opened", [(opened, channels) for opened, _, channels in s.opens], [(True, "2")])
    s.within("the open", s.opens[0][1], HOST_PATIENCE_MS, HOST_PATIENCE_MS)
    # (the kernel library is told the channels after its open came back)
    shape = {"alsa": r"shape 2 3 (\d) ", "pulse": r"play .* 3 48000 (\d) ", "windows": r"open \d+ \d+ (\d) "}[s.kind]
    s.expect("the channels of each open", [m[1] for m in (re.match(shape, call) for call in s.run.calls) if m],
             ["2" if s.kind == "alsa" else "6", "2"])
    _, past_last, active = s.wrote[0]
    s.plays_to(past_last, whole=True)
    if not active or len(s.numbers) < FRAMES_PER_SECOND:
        s.problems.append(f"{len(s.numbers)} frames, output open: {active}")
    begins = f"from {s.numbers[0] // FRAMES_PER_MS} ms later" if s.numbers else "never"
    return (f"no answer to the open for a while: silence after {s.opens[0][1]} ms, the sound {begins}, "
            f"in the channels the game goes by")


def opens_late_and_is_lost(s):
    s.expect("said", s.said, [UNANSWERED_YET, found_line(s.kind), lost_line(s.kind), found_line(s.kind)])
    s.plays_to(s.wrote[0][1])
    # The stand-in resets its write count on each open. The second host must take at least one frame.
    before_failure = WRITES_BEFORE_FAILURE * HOST_WRITE_FRAMES
    if not before_failure < len(s.numbers) <= 2 * before_failure:
        s.problems.append(f"{len(s.numbers)} frames")
    return "a host that opened late and is lost after a second: said, and opened again"


def answers_late_with_nothing(s):
    s.expect("said", s.said, [UNANSWERED_YET, found_line(s.kind)])
    s.expect_active_writes()
    s.plays_through_second_write()
    return "no answer to the open, then that the host has nothing now: waited for, and played on when it has"


def nothing_then_a_card(s):
    s.expect("said", s.said, [UNANSWERED_YET, found_line("alsa")])
    s.expect("the card's opens", [call for call in s.run.calls if call.startswith("open ")], ["open default 0 1"])
    s.expect_active_writes()
    s.plays_through_second_write(whole=True)
    return "auto, no answer to the server's open, then nothing there, then a card: played on it, no frame left out"


def answers_at_last(s):
    s.expect("said", s.said, [SERVER_SILENT, "sound: auto output: pulse", lost_line("pulse"), found_line("pulse")])
    s.expect("the server's opens", len([call for call in s.run.calls if call.startswith("play ")]), 1)
    s.plays_through_second_write()
    return "auto, a server that says nothing, and no card: opened once it answers, and not before"


def closed_before_it_opened(s):
    s.expect("said", s.said, [UNANSWERED_YET])
    s.expect_opens(True, True)
    s.within("the first open", s.opens[0][1], HOST_PATIENCE_MS, HOST_PATIENCE_MS)
    s.within("the first close", s.closes[0], 0, 0)
    s.expect("the second device's frames", s.numbers, list(range(*s.wrote[0][:2])))
    return (f"closed before the open answered (the close took {s.closes[0]} ms): the next device plays all of its "
            f"{len(s.numbers)} frames")


def question_unanswered(s):
    s.expect("said", s.said, [UNANSWERED_YET])
    s.expect_opens(True)
    s.within("the open", s.opens[0][1], HOST_PATIENCE_MS, HOST_PATIENCE_MS)
    s.within("the close", s.closes[0], 0, 0)
    s.expect("the channels at the open and once the answer (six) came", [s.opens[0][2], *s.channels_after_sleep], ["2", "2"])
    s.expect("frames taken", len(s.numbers), 0)
    return f"no answer to the question: silence after {s.opens[0][1]} ms, the late answer changes nothing"


def replaced_before_the_answer(s):
    s.expect("said", s.said, [UNANSWERED_YET])
    s.expect_opens(True, False)
    s.expect("channels", [channels for _, _, channels in s.opens] + s.channels_after_sleep, ["2", "2", "2"])
    return "the first device's late answer leaves the next device in stereo"


def write_held_up(s, then_plays=True):
    """Check that a device opened while the previous write is stuck stays silent.
    The output thread is still in the host library. If THEN_PLAYS is true, check that a third
    device plays every frame after the write returns. Otherwise the program exits after the write returns.
    """
    s.expect("said", s.said, [left_behind(s.kind), UNANSWERED])
    expected_opens = (True, False, True) if then_plays else (True, False)
    s.expect_opens(*expected_opens)
    s.within("the first close", s.closes[0], HOST_GRACE_MS, HOST_GRACE_MS + HELD_WRITE_ALLOWANCE_MS)
    s.within("the second open", s.opens[1][1], 0, 0)
    label = f"a write held up through the close ({s.closes[0]} ms): a device made then is silent, "
    if not then_plays:
        return label + "and the program ends cleanly once the write came back"
    first, past_last, _ = s.wrote[1]
    s.expect("the third device's frames", [n for n in s.numbers if n >= first], list(range(first, past_last)))
    return label + f"the one after it plays all of its {past_last - first} frames"


def host_away(s):
    """What is played before and after is in order, and what was missed is counted, but for the failed write's own frames"""
    s.expect("said", s.said, [lost_line(s.kind), found_line(s.kind)])
    sent, tried = s.wrote[-1][1], s.run.calls.count("refused 0")
    largest_step = max(s.steps, default=0)
    after = len(s.steps) - s.steps.index(largest_step) if s.steps else 0
    missing = sent - len(s.numbers) - s.dropped
    s.plays_to(sent)
    s.expect("the first frame", s.numbers[:1], [0])
    if not 0 <= missing <= HOST_WRITE_FRAMES:
        s.problems.append(f"{len(s.numbers)} taken + {s.dropped} dropped of {sent}")
    if not tried or after < MIN_RECOVERED_FRAMES or largest_step < MIN_STEP_FRAMES:
        s.problems.append(f"{tried} opens refused, a step of {largest_step} frames, {after} after it")
    s.expect("active", [active for _, _, active in s.wrote], [True] * len(s.wrote))
    return (f"a failed write, the host away for a while: opened again at try {tried + 1}, "
            f"{after} frames played after a step of {largest_step}")


def takes_no_write(s):
    s.expect("said", [line for line in s.said if "stopped" not in line], [lost_line(s.kind)])
    times = [int(m[1]) for m in (re.fullmatch(rf"sound: {s.kind} output: the host stopped (\d+) times", line)
                                 for line in s.said) if m]
    if len(times) != 1 or times[0] < 2 or s.numbers:
        s.problems.append(f"the host stopped {times} times, {len(s.numbers)} frames taken")
    return f"a device that takes no write, opened {times[0] if times else '?'} times: none is said to play"


def asleep(s):
    """Check that the open and the close still wait for the host when the PC sleeps for an hour in the middle of each.
    A steady clock counts the sleep on some systems, so the wait must go on."""
    s.expect("said", s.said, [])
    s.expect_opens(True)
    s.within("the open", s.opens[0][1], 4 * NAP_MS, 4 * NAP_MS)
    s.within("the close", s.closes[0], 4 * NAP_MS, 4 * NAP_MS)
    s.expect("the frames", s.numbers, list(range(*s.wrote[0][:2])))
    return (f"asleep for an hour in the middle of the open and of the close: both waited for ({s.opens[0][1]} and "
            f"{s.closes[0]} ms), all {len(s.numbers)} frames")


def wall_clock_set_back(s):
    s.expect("said", s.said, [])
    s.expect("frames taken", len(s.numbers), s.wrote[0][1])
    s.expect("frames dropped", s.dropped, 0)
    s.problems += hold_up_problems(s.run.spells(s.kind))
    return f"the wall clock set back 20 s in the middle: all {len(s.numbers)} frames on time"


def judged(judge, run, kind):
    steps = Steps(run, kind)
    label = judge(steps)
    return f"{kind}: {label}", steps.problems


def failing_host_runs(kind):
    """Return the scripted host failure cases for KIND.
    Each case gives the program arguments, settings and a judge that returns a label and a list of problems.
    """
    def case(judge, *steps, **settings):
        settings = {f"SOUND_STAND_IN_{name}": value for name, value in settings.items()}
        return ["steps", *steps], dict(settings, SOUND_STAND_IN_APPEND="1"), partial(judged, judge)
    if kind == "windows":       # its steps have no "set"
        return [case(partial(write_held_up, then_plays=False), "open", "write:1000", "close", "open", "close", "sleep:7000",
                     HOLD=HOLD_NEXT_WRITE),
                case(opens_late, "open", "write:16000", "close", STALL=f"open:{HOST_PATIENCE_MS + 1000}",
                     SPEAKERS=SIX_SPEAKERS[kind])]
    answers = "set:SOUND_STAND_IN_STALL="
    return [
        case(last_sound_hangs, "open", "write:500", "close", STALL="drain:30000"),
        case(opens_late, "open", answers, "write:5500", "close", STALL=OPENS_LATE, SPEAKERS=SIX_SPEAKERS[kind]),
        case(opens_late_and_is_lost, "open", answers, "write:5500", "close", STALL=OPENS_LATE,
             FAIL_AFTER=str(WRITES_BEFORE_FAILURE)),
        case(answers_late_with_nothing, "open", answers, "write:3500", "set:SOUND_STAND_IN_REFUSE=", "write:2500", "close",
             STALL=OPENS_LATE, REFUSE=kind),
        case(closed_before_it_opened, "open", "close", answers, "sleep:4500", "open", "write:500", "close", STALL=OPENS_LATE),
        case(question_unanswered, "open", "sleep:4500", "close", STALL=ASKED_LATE, SPEAKERS=SIX_SPEAKERS[kind]),
        case(replaced_before_the_answer, "open", "close", "set:HALO2_PORT_SOUND_OUTPUT=", "open", "sleep:4500", "close",
             STALL=ASKED_LATE, SPEAKERS=SIX_SPEAKERS[kind]),
        case(write_held_up, "open", "write:1000", "close", "set:SOUND_STAND_IN_HOLD=", "open", "sleep:7000", "open",
             "write:500", "close", HOLD=HOLD_NEXT_WRITE),
        case(host_away, "open", "set:SOUND_STAND_IN_FAIL_AFTER=", f"set:SOUND_STAND_IN_REFUSE={kind}", "write:2500",
             "set:SOUND_STAND_IN_REFUSE=", "write:2500", "close", FAIL_AFTER="20"),
        case(takes_no_write, "open", "write:4500", "close", FAIL_AFTER="all"),
        case(asleep, f"nap:{NAP_MS}", "open", "write:1000", f"nap:{NAP_MS}", "close",
             STALL=f"open:{4 * NAP_MS},drain:{4 * NAP_MS}"),
        case(wall_clock_set_back, "wall:20", "open", "write:1000", "close")]


def late_card_run(settings):
    """Return the case where automatic output selection falls back to ALSA after a late server response.
    The server refuses playback and the ALSA library is unavailable at first.
    SETTINGS supplies the library path that the test restores during playback.
    """
    card = settings["HALO2_PORT_SOUND_ALSA_LIBRARY"]
    return (["steps", "open", "set:SOUND_STAND_IN_STALL=", "write:3500", f"set:HALO2_PORT_SOUND_ALSA_LIBRARY={card}",
             "write:3000", "close"],
            {"SOUND_STAND_IN_APPEND": "1", "SOUND_STAND_IN_STALL": OPENS_LATE, "SOUND_STAND_IN_REFUSE": "pulse",
             "HALO2_PORT_SOUND_ALSA_LIBRARY": f"{card}.not-yet"}, partial(judged, nothing_then_a_card))


def silent_server_run():
    """With no card, auto keeps asking the silent server. Hide the library after the first query
    so the retry can succeed only with the handle that query saved."""
    return (["steps", "open", "set:HALO2_PORT_SOUND_PULSE_LIBRARY=no_such_library", "write:2000",
             "set:SOUND_STAND_IN_SPEAKERS=", "write:4000", "close"],
            {"SOUND_STAND_IN_APPEND": "1", "SOUND_STAND_IN_SPEAKERS": "never", "SOUND_STAND_IN_REFUSE": "alsa"},
            partial(judged, answers_at_last))


# A device that goes away (a headset pulled out) or is not there at the start, for LOST_MS while numbered frames come every
# 20 ms. The output asks for one every second, so one plays again about a second after it can. The frames taken are in
# order, with one gap. The gap holds what came meanwhile, without the newest frames, which the queue kept. For a device
# that only stopped it also holds the output's patience of two seconds (STUCK_PATIENCE_MS). LOST_SLACK_MS is a busy
# machine's.
RUN_FRAMES = 7 * FRAMES_PER_SECOND
LOST_DEVICE_ARGS = ("passes", RUN_FRAMES, "20")
LOST_MS = 1500
LOST_SLACK_MS = 1200
STUCK_PATIENCE_MS = 2000
LOST_HOW = {"write": "the next write refused", "stuck": "nothing given back, the reset and the close failing",
            "shape": "the next write refused, then its format", "absent": "none from the start",
            "taken": "another program's from the start", "halfway": "one that opens and then refuses, from the start"}
FROM_THE_START = ("absent", "taken", "halfway")
LOST_BY = {"windows": ("write", "stuck", "absent", "taken", "halfway"), "alsa": ("write", "shape", "absent"),
           "pulse": ("write", "absent")}
# A Windows PC's timer ticks every 15.6 ms unless a program asks for finer ticks, and a sleep lasts to the end of a tick. The
# output looks for a stuck device's blocks between sleeps of 1 ms: a patience counted in sleeps would last 31 s, not 2.
COARSE_TICK_US = "15625"


def lost_device(run, kind, how, auto=None):
    """Check that playback recovers from a lost device and reaches the last frame with a single gap.
    AUTO is the output that auto named first, even if it is the one that plays."""
    said = [line for line in run.stderr if not re.fullmatch(
        rf"sound: {kind} output: (\d+ underruns, \d+ frames dropped|followed the device's clock: .*)", line)]
    problems = run.write_problems()
    if said != ([f"sound: auto output: {auto}"] if auto else []) + [lost_line(auto or kind), found_line(kind)] or \
            "STOPPED" in run.stdout or run.value("ACTIVE") != ["1"]:
        problems.append("said " + " | ".join(run.stderr))
    taken = run.numbers()
    gaps = [(at, step - 1) for at, step in enumerate(frame_steps(taken), 1) if step != 1]
    if how in FROM_THE_START:
        gaps.insert(0, (0, taken[0] if taken else -1))
    else:       # the device's own count of what it had taken when it went
        gone = [int(line.split()[1]) for line in run.calls if line.startswith("gone ")]
        if gone != [at for at, _ in gaps[:1]] or taken[:1] != [0]:
            problems.append(f"the device went after {gone} frames, the first gap is {gaps[:1]}")
    if any(line.startswith("kept ") for line in run.calls):
        problems.append("blocks that the device still had were touched")
    least = 0 if how == "stuck" else LOST_MS - QUEUE_DEFAULT_MS
    most = LOST_MS + 1000 + LOST_SLACK_MS + (STUCK_PATIENCE_MS if how == "stuck" else 0)
    if len(gaps) != 1 or not least * FRAMES_PER_MS <= gaps[0][1] <= most * FRAMES_PER_MS:
        problems.append(f"{len(taken)} frames taken, gaps {gaps[:4]}")
    if taken[-1:] != [RUN_FRAMES - 1]:
        problems.append(f"the last frame taken is {taken[-1:]}, not {RUN_FRAMES - 1}")
    return (f"{'auto, then ' if auto else ''}{kind}: a device gone for {LOST_MS} ms ({LOST_HOW[how]}): found again, and "
            f"played to the end (a gap of {gaps[0][1] // FRAMES_PER_MS if gaps else 0} ms, {run.write_text()})", problems)


def lost_device_runs(kind):
    """Return the device loss and recovery cases for KIND.
    Each case gives the program arguments, settings and a judge that returns a label and a list of problems.
    """
    runs = [(LOST_DEVICE_ARGS, lost_settings(kind, how), partial(lost_device, how=how))
            for how in LOST_BY[kind]]
    if kind == "windows":
        def coarse(run, kind):
            label, problems = lost_device(run, kind, "stuck")
            return label + f", every sleep a whole tick of {int(COARSE_TICK_US) / 1000:.1f} ms", problems
        runs.append((LOST_DEVICE_ARGS, dict(lost_settings(kind, "stuck"), SOUND_TEST_TICK_US=COARSE_TICK_US),
                     coarse))
    return runs


def lost_settings(kind, how):
    writes = 0 if how in FROM_THE_START else WRITES_BEFORE_FAILURE
    settings = {"SOUND_STAND_IN_LOSE": f"{writes}:{LOST_MS}:{how}",
                "SOUND_STAND_IN_APPEND": "1"}
    # The Linux libraries are loaded again at each look, and keep the time here.
    # saved_deadline_text in outputs_test_host.h accepts only a field exactly 20 characters long.
    if kind != "windows":
        settings["SOUND_STAND_IN_LOST"] = "0" * 20
    return settings


def auto_waits_runs():
    """auto with neither a server nor a card at the start: (arguments, settings, judge, the output that comes)"""
    return [(LOST_DEVICE_ARGS, dict(lost_settings(comes, "absent"), **extra),
             partial(lost_device, how="absent", auto="pulse"), comes)
            for comes, extra in (("pulse", {}), ("alsa", {"SOUND_STAND_IN_REFUSE": "pulse"}))]
