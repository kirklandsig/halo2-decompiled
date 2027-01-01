"""Test the host outputs in output.c, host_output.c, alsa.c, pulse.c and output_windows.c.
Start with linux_outputs or windows_outputs. Both use outputs_test.c and the mixer's recordings
with stand-ins for the host libraries (outputs_test_host.h). See installed_library for the system's
ALSA library and wine_devices for Wine's wave calls. No check needs a sound card or a sound server.
"""
from pathlib import Path
import struct
import time

from test_bench import LIBRARY_SETTING, WAVE_HEADER_BYTES, wave_data
from test_build import OUT
from test_lost_hosts import (
    auto_waits_runs, failing_host_runs, late_card_run, lost_device_runs, lost_line, silent_server_run)
from test_queue import (
    FOLLOW_CASES, HELD_HOST, HOST_WRITE_FRAMES, QUEUE_SETTINGS, SETTING_FRAMES, SHORT_HOLD, follow_check, held_host,
    minute_runs, queue_setting, reported, sent_in_order, short_hold, slow_host)
from test_reference import INSTALL, check_game_capture
from test_runs import first_difference
from test_speakers import (
    ALSA_PAIR_OPENED, ALSA_SIX_OPENED, PULSE_PAIR_OPENED, PULSE_SIX_OPENED, WINDOWS_PAIR_OPENED, WINDOWS_SIX_OPENED)
from test_windows import NO_DRIVER

NO_WAY = ", as no way to the speakers opened: check-pc, beside the program, says what is missing"
# The output tests intercept both wall and steady clocks on Linux and the port's nanosleep on Windows.
FILES = ("output", "wave_file", "host_output", "clock_follow", "pulse", "alsa", "output_windows")
WRAPS = {"linux": ("__clock_gettime64",), "windows": ("port_host_nanosleep",)}
# it ends by itself after so many seconds, from a thread that runs before anything else starts
LIMIT = ("limit", "300")
WINDOWS_REPLAYS = (("mix-check.wav", ()), ("game-impulse.wav", ("paced",)))
WHOLE_QUEUE_MS = "2000"     # for the 430 ms game_test renders at once on the test clock

# The calls of a whole run: the open, and the end with the frames taken
# PulseAudio prints the stream flags in hex (2000 asks it to adjust latency).
# Windows prints the default device number 4294967295 before the format, then the callback, its argument and the flags.
OPENED = {"alsa": ["open default 0 1", "wait 0", ALSA_PAIR_OPENED],
          "pulse": [PULSE_PAIR_OPENED + " 2000"],
          "windows": ["open 4294967295 " + WINDOWS_PAIR_OPENED + " 0 0 0"]}
ENDED = {"alsa": ["drain", "close {}"], "pulse": ["drain", "free {}"], "windows": ["reset", "close {}"]}
MISSING = {"alsa": "sound: ALSA unavailable, using silence" + INSTALL % "libasound.so.2",
           "pulse": "sound: PulseAudio unavailable, using silence" + INSTALL % "libpulse.so.0",
           "windows": "sound: Windows wave output unavailable, using silence. Restart the PC, and see whether other programs "
                      "play sound"}
NO_LIBRARY = "no_such_sound_library"

# One more configuration of Wine: its driver for the kernel sound library alone, on that library's null device, which takes
# samples and plays nothing. That device goes faster than real time and in bursts, so its underruns are told, not checked.
NULL_DEVICE = dict(NO_DRIVER, WINEDLLOVERRIDES="winepulse.drv,wineoss.drv,winecoreaudio.drv=d",
                   HALO2_PORT_SOUND_WINDOWS_LIBRARY=None)
NULL_DEVICE_CONFIG = "pcm.!default {\n    type null\n}\n"
# A program that ends while a thread of its own starts or ends is now and then ended with a fault of Wine's own. The queue's
# thread and the stand-in's start once and stay, so a short run should end cleanly each time.
REPEAT_RUNS = 48
REPEAT_AT_ONCE = 12


class Runs:
    """Runs of outputs_test on one bench: short ones, one after another, and long ones that go on beside them"""

    def __init__(self, bench, check):
        self.bench, self.check, self.going = bench, check, []

    def start(self, output, arguments, **settings):
        return self.bench.start("outputs_test", [*LIMIT, *arguments], HALO2_PORT_SOUND_OUTPUT=output, **settings)

    def run(self, output, *arguments, **settings):
        return self.start(output, arguments, **settings).finish()

    def judge(self, kind, judge, arguments, settings):
        self.check(*judge(self.run(kind, *arguments, **settings), kind))

    def later(self, output, kind, arguments, settings, judge):
        """Start a run with OUTPUT as the game's output setting and save it for finish.
        finish passes the completed run and KIND to JUDGE. When OUTPUT is "auto",
        KIND names the host expected to play, which can differ from the first choice.
        """
        self.going.append((self.start(output, arguments, **settings), kind, judge))

    def finish(self):
        for started, kind, judge in self.going:
            try:
                self.check(*judge(started.finish(), kind))
            except (RuntimeError, IndexError, ValueError) as error:
                self.check(f"{kind}: {' '.join(started.command[-4:])} {started.own}", [f"{type(error).__name__} {error}"[-2000:]])


def long_runs(runs, kind):
    calls = OPENED[kind] + ENDED[kind]
    for arguments, settings, judge in minute_runs(kind, calls) + failing_host_runs(kind) + lost_device_runs(kind):
        runs.later(kind, kind, arguments, settings, judge)


def messages_unless(run, ok):
    """Return all messages in order as one problem if the check fails, even when the host said nothing."""
    return [] if ok else ["said " + " | ".join(run.stderr)]


def short_runs(runs, kind):
    """What every output must do, with its library, its device, or neither there"""
    check = runs.check
    run = runs.run(kind, "gap")
    check(f"{kind}: a pause longer than the host holds is one underrun, every frame kept",
          sent_in_order(run, 9600) + reported(run, kind) +
          ([] if run.counts(kind)[0] == len(run.spells(kind)) == 1 else ["not one underrun"]))
    runs.judge(kind, slow_host, ["burst", "24000"], {"SOUND_STAND_IN_SLOW": "4", "HALO2_PORT_SOUND_QUEUE_MS": "50"})
    runs.judge(kind, held_host, *HELD_HOST)
    runs.judge(kind, short_hold, *SHORT_HOLD)
    # The usual 100 ms in the queue and the device, then 400 ms to the headset.
    run = runs.run(kind, "steps", "open", "write:3500", "behind", "close", SOUND_STAND_IN_DELAY_MS="400")
    delay = run.number("BEHIND") / 48
    check(f"{kind}: playback delay includes the wireless headset's delay ({delay:.0f} ms total)",
          [] if 460 <= delay <= 560 else ["not 460 to 560"])
    writes_before_failure = 3
    run = runs.run(kind, "gap", SOUND_STAND_IN_FAIL_AFTER=str(writes_before_failure), SOUND_STAND_IN_APPEND="1")
    whole = run.numbers()[:writes_before_failure * HOST_WRITE_FRAMES]
    reported_loss = ("STOPPED" not in run.stdout and run.stderr[:1] == [lost_line(kind)] and
                     run.stderr.count(lost_line(kind)) == 1)
    check(f"{kind}: a host that fails: said once, the end does not wait for it",
          messages_unless(run, reported_loss and whole and whole == list(range(len(whole)))))
    run = runs.run(kind, "burst", "480", **{LIBRARY_SETTING[kind]: NO_LIBRARY})
    check(f"{kind}: without its library: silence, said once",
          messages_unless(run, run.stderr == [MISSING[kind]] and run.value("ACTIVE") == ["0"] and not run.data))
    run = runs.run(kind, "burst", "480", SOUND_STAND_IN_REFUSE="wave" if kind == "windows" else kind)
    check(f"{kind}: no device: the output waits for one",
          messages_unless(run, run.stderr[:1] == [lost_line(kind)] and run.value("ACTIVE") == ["1"] and not run.data))


def auto_takes(runs, wanted, **settings):
    """What the setting "auto" takes, said once"""
    run = runs.run("auto", "burst", "4800", **settings)
    expected = f"sound: auto output: {wanted}" + (NO_WAY if wanted == "silence" else "")
    problems = messages_unless(run, run.stderr == [expected])
    if wanted == "silence":
        if run.value("ACTIVE") != ["0"] or run.data:
            problems.append("an output opened or played sound")
    else:
        problems += sent_in_order(run, 4800)
    runs.check(f"auto takes {wanted}" + (f" with {', '.join(settings.values())}" if settings else ""), problems)


def start_follow_tests(bench):
    """Start each clock test and keep its case with the process for follow_check."""
    follow_runs = []
    for case in FOLLOW_CASES:
        ppm, seconds, mode, change = case
        arguments = [ppm, seconds, mode]
        if change:
            arguments.append(change)
        follow_runs.append((case, bench.start("follow_test", arguments)))
    return follow_runs


def check_silent_outputs(runs):
    """Check that disabling output is silent and an unknown output gives a warning."""
    off = runs.run("off", "burst", "480")
    off_problems = messages_unless(off, not off.stderr)
    if off.data:
        off_problems.append("played sound")
    if off.value("ACTIVE") != ["0"]:
        off_problems.append("an output opened")
    runs.check("off is silence, and nothing is said of it", off_problems)
    run = runs.run("nowhere", "burst", "480")
    warning = "sound: no output named nowhere, using silence. HALO2_PORT_SOUND_OUTPUT takes auto, pulse or alsa"
    runs.check("an output that does not exist", messages_unless(
        run, run.stderr == [warning] and run.value("ACTIVE") == ["0"] and not run.data))


def linux_outputs(bench, check):
    """Start the long Linux runs and perform the short checks.
    Call the returned function to collect and check the clock and output runs that are still in progress.
    """
    bench.program("outputs_test", FILES, WRAPS["linux"])
    # A numbered pair occupies just the front of a six-channel frame.
    for quiet in (False, True):
        args = ["steps", "open", "write:10", "close"]
        if quiet:
            args.insert(0, "silent")
        recording = bench.record("outputs_test", args, channels=6)
        correct = len(recording) == 480 and all(
            recording.frame(i) == (0 if quiet else i, 0, 0, 0, 0, 0) for i in range(480))
        check(("silent" if quiet else "numbered") + " stereo on six speakers", [] if correct else ["wrong frame layout"])
    bench.program("follow_test", ("clock_follow",))
    retry = bench.start("follow_test", ["retry"]).finish().value("RETRY")
    check("on a coarse clock a lost device is tried again after one second",
          [] if retry == ["1", "1000000"] else [f"opened, microseconds waited: {retry}"])
    answer = bench.start("follow_test", ["answer"]).finish().value("ANSWER")
    check("a host that starts just as the game's wait for it ends: the output is taken as it is, with every frame",
          [] if answer == ["1", "0", "4800"] else [f"answered, a queue for later, frames taken: {answer}"])
    runs = Runs(bench, check)
    for kind in bench.outputs:
        long_runs(runs, kind)
    runs.later("auto", "alsa", *late_card_run(bench.settings()))
    runs.later("auto", "pulse", *silent_server_run())
    for arguments, settings, judge, comes in auto_waits_runs():
        runs.later("auto", comes, arguments, settings, judge)
    follow_runs = start_follow_tests(bench)

    for kind in bench.outputs:
        mixer_through(bench, check, kind)
        short_runs(runs, kind)
    six_on_two_speakers(runs, "alsa")
    auto_takes(runs, "pulse")
    auto_takes(runs, "alsa", HALO2_PORT_SOUND_PULSE_LIBRARY=NO_LIBRARY)
    auto_takes(runs, "alsa", SOUND_STAND_IN_REFUSE="pulse")
    auto_takes(runs, "silence", HALO2_PORT_SOUND_PULSE_LIBRARY=NO_LIBRARY, HALO2_PORT_SOUND_ALSA_LIBRARY=NO_LIBRARY)
    check_silent_outputs(runs)
    for text, ms in QUEUE_SETTINGS:
        check(*queue_setting(runs.run("alsa", "burst", SETTING_FRAMES, HALO2_PORT_SOUND_QUEUE_MS=text,
                                      SOUND_STAND_IN_HOLD="0:300"), "alsa", text, ms))
    installed_library(runs)
    six_through_the_usual_device(runs)

    def rest():
        for case, started in follow_runs:
            check(*follow_check(*case, "\n".join(started.finish().stdout)))
        runs.finish()
    return rest


def replay_problems(run, kind, wanted):
    """Compare frames with the stereo wave data and host calls with OPENED and ENDED for that frame count."""
    problems = []
    if run.data != wanted:
        problems.append(f"other frames from {first_difference(run.data, wanted)} on")
    calls = run.plain_calls()
    if calls != [call.format(len(wanted) // 4) for call in OPENED[kind] + ENDED[kind]]:
        problems.append(f"calls {calls}")
    return problems


def mixer_through(bench, check, kind):
    """The mixer's own spans through an output, held against the wave file's, and the game's capture checked separately"""
    run = bench.start("mixer_test", [], HALO2_PORT_SOUND_OUTPUT=kind).finish()
    wanted = wave_data(OUT / "mix-check.wav")
    problems = reported(run, kind) + ([] if "OUTPUT 0 1" in run.stdout else ["the output is not open"])
    problems += replay_problems(run, kind, wanted)
    check(f"{kind}: the mixer's spans ({len(wanted) // 4} frames)", problems)
    run = bench.start("game_test", ["capture"], HALO2_PORT_SOUND_OUTPUT=kind, HALO2_PORT_SOUND_QUEUE_MS=WHOLE_QUEUE_MS).finish()
    found = []
    check_game_capture(lambda label, problems=(): found.extend(problems), "\n".join(run.stdout),
                       list(struct.iter_unpack("<hh", run.data)))
    if run.counts(kind)[1]:
        found.append("frames dropped")
    check(f"{kind}: the game's impulse and its cached packets ({len(run.data) // 4} frames)", found)


def installed_library(runs):
    """Check how the installed ALSA library handles a missing plugin and a missing device.
    A missing plugin for the sound server cannot appear by waiting for a device.
    For a missing device the output retries once a second and reloads the library each time.
    Check that the process does not keep accumulating memory as it retries.
    """
    settings = {"HALO2_PORT_SOUND_ALSA_LIBRARY": "", "HALO2_PORT_SOUND_ALSA_DEVICE": "port_test_no_such_device"}
    devices = runs.bench.folder / "no_such_bridge.conf"
    devices.write_text("pcm.!default { type port_test_no_such_bridge }\n")
    run = runs.run("auto", "burst", "480", HALO2_PORT_SOUND_PULSE_LIBRARY=NO_LIBRARY, HALO2_PORT_SOUND_ALSA_LIBRARY="",
                   ALSA_CONFIG_PATH=str(devices))
    runs.check("auto: the installed library lacks its way to the sound server: silence, and where to look",
               messages_unless(run, run.stderr == ["sound: auto output: silence" + NO_WAY]))
    run = runs.run("alsa", "burst", "480", **settings)
    runs.check("alsa: the installed library, no such device: the output waits for one",
               messages_unless(run, run.stderr == [lost_line("alsa")] and run.value("ACTIVE") == ["1"]))
    started = runs.start("alsa", ["silent", "passes", 9 * 48000, "20"], **settings)
    sizes = []
    for seconds in (2.5, 4.5):
        time.sleep(seconds)
        status = Path(f"/proc/{started.process.pid}/status").read_text()
        sizes.append(next(int(line.split()[1]) for line in status.splitlines() if line.startswith("VmRSS")))
    run = started.finish()
    # The long wait can also report frames dropped while the device was absent.
    waiting = run.stderr[:1] == [lost_line("alsa")] and run.value("ACTIVE") == ["1"]
    runs.check(f"alsa: the wait keeps no memory ({sizes[0]} KB, then {sizes[1]})",
               messages_unless(run, waiting) +
               ([] if sizes[1] - sizes[0] < 100 else ["it grows"]))


def windows_outputs(bench, check):
    """Start the long Windows runs and perform the short checks under Wine.
    Call the returned function to check the long runs and then repeat the short playback test.
    """
    bench.program("outputs_test", FILES, WRAPS["windows"])
    runs = Runs(bench, check)
    long_runs(runs, "windows")
    for name, pace in WINDOWS_REPLAYS:
        run = runs.run("windows", "replay", f"{bench.drive}{OUT / name}", *pace)
        wanted = wave_data(OUT / name)
        problems = reported(run, "windows") + replay_problems(run, "windows", wanted)
        check(f"windows: the mixer's {name} {'at its own pace' if pace else 'at once'} ({len(wanted) // 4} frames)", problems)
    short_runs(runs, "windows")
    six_on_two_speakers(runs, "windows")
    auto_takes(runs, "windows")
    auto_takes(runs, "silence", HALO2_PORT_SOUND_WINDOWS_LIBRARY=NO_LIBRARY)
    # the library's own thread is still in its code after the close: the output keeps the library loaded
    run = runs.run("windows", "wait", "300", "burst", "4800")
    check("windows: the program ends cleanly 300 ms after the close, the library's own thread still running",
          sent_in_order(run, 4800) + reported(run, "windows") + ([] if run.calls[-1:] == ["close 4800"] else [str(run.calls[-1:])]))
    wine_devices(runs)

    def rest():
        runs.finish()
        bad = repeated_burst(runs)      # Run the bursts last to avoid delaying the long runs' threads.
        check(f"windows: a short run ends cleanly, {REPEAT_RUNS} times, {REPEAT_AT_ONCE} at once", bad[:3])
    return rest


SIX_FRAMES = 9600       # what the runs of outputs_test.c with six channels play
SIX_TRIED = {"alsa": ALSA_SIX_OPENED, "pulse": PULSE_SIX_OPENED, "windows": WINDOWS_SIX_OPENED}


def folded_six(frames):
    """What outputs_test.c's six channels come to on two speakers"""
    # sound_fold_down gives the center and rear channels about 0.707 and the low channel half.
    surround_weight, half_weight, denominator = 181, 128, 256

    def folded(i):
        # Reproduce frame i from six in outputs_test.c. Both rear channels carry the same sample.
        front = (i % 7000 if i % 100 else 20000, -(i % 5000))
        rear = 5 * i % 3000 - 1500 if i % 100 else 32000
        center, low = 3 * i % 4000, 12345
        others = int(((center + rear) * surround_weight + low * half_weight) / denominator)
        return [max(-32768, min(32767, side + others)) for side in front]
    return struct.pack(f"<{2 * frames}h", *(value for i in range(frames) for value in folded(i)))


def folded_problems(kind, data, said):
    line = f"sound: {kind} output: the device takes no six channels, playing them as two"
    return [] if data == folded_six(SIX_FRAMES) and line in said else [f"{len(data) // 4} frames, said " + " | ".join(said)]


def six_on_two_speakers(runs, kind):
    """Six speakers asked for on a device of two. Check the front pair with the other channels folded in."""
    six = {"SOUND_STAND_IN_APPEND": "1", "HALO2_PORT_SOUND_CHANNELS": "6"}
    # Give the stand-in a maximum of at least six so alsa.c tries six. The default is two.
    # alsa.c also tries six if the device gives no answer.
    says_six = {"SOUND_STAND_IN_SPEAKERS": "2-8"} if kind == "alsa" else {}
    run = runs.run(kind, "six", str(SIX_FRAMES), SOUND_STAND_IN_REFUSE="six", **six, **says_six)
    tried = any(SIX_TRIED[kind] in call for call in run.calls)
    problems = folded_problems(kind, run.data, run.stderr) + (
        [] if tried else ["six were not tried: " + " | ".join(run.calls[:6])])
    runs.check(f"{kind}: six channels refused: played as two, with the center, the rear and the low frequency", problems)
    if kind == "alsa":
        run = runs.run(kind, "six", str(SIX_FRAMES), SOUND_STAND_IN_SPEAKERS="2-2", **six)
        tried = any(SIX_TRIED[kind] in call for call in run.calls)
        runs.check("alsa: a device of two under a library that takes six for it: the same",
                   folded_problems(kind, run.data, run.stderr) + (["six were tried"] if tried else []))


def six_through_the_usual_device(runs):
    """Check that the port mixes all six channels into stereo through the installed ALSA library.
    The test's default ALSA plug accepts six channels over two but would keep only the front pair.
    A file records what reaches the two-channel device.
    """
    heard, devices = runs.bench.folder / "usual_device.raw", runs.bench.folder / "usual_device.conf"
    heard.unlink(missing_ok=True)
    devices.write_text('pcm.!default { type plug slave { channels 2 format S16_LE rate 48000 pcm { type file slave.pcm { type null } '
                       f'file "{heard}" format "raw" }} }} }}\n')
    run = runs.run("alsa", "six", str(SIX_FRAMES), HALO2_PORT_SOUND_ALSA_LIBRARY="", ALSA_CONFIG_PATH=str(devices),
                   HALO2_PORT_SOUND_CHANNELS="6")
    data = heard.read_bytes() if heard.exists() else b""
    runs.check("alsa: the installed library's usual device over one of two: six channels are played as two, none left out",
               folded_problems("alsa", data, run.stderr))


def wine_devices(runs):
    """Wine's own wave calls: with no driver, a PC without a device, and on the null device"""
    for output, first in (("windows", []), ("auto", ["sound: auto output: windows"])):
        run = runs.run(output, "silent", "burst", "4800", HALO2_PORT_SOUND_WINDOWS_LIBRARY=None)
        runs.check(f"{output}: Wine's wave calls without a driver: said so, and waited for a device",
                   messages_unless(run, run.stderr == first + [lost_line("windows")] and run.value("ACTIVE") == ["1"]))
    config = runs.bench.folder / "null-device.conf"
    config.write_text(NULL_DEVICE_CONFIG)
    device = dict(NULL_DEVICE, ALSA_CONFIG_PATH=str(config))
    for name, pace in WINDOWS_REPLAYS:
        frames = ((OUT / name).stat().st_size - WAVE_HEADER_BYTES[2]) // 4
        run = runs.run("windows", "silent", "replay", f"{runs.bench.drive}{OUT / name}", *pace, **device)
        problems = reported(run, "windows") + run.write_problems()
        if run.value("ACTIVE") != ["1"] or run.value("SENT") != [str(frames)] or "STOPPED" in run.stdout:
            problems.append("not open, or not every frame sent: " + " ".join(run.stdout))
        runs.check(f"windows: Wine's null device takes the mixer's {name} {'at its own pace' if pace else 'at once'} ({frames} "
                   f"frames, {run.write_text()}, {run.counts('windows')[0]} underruns)", problems)
    run = runs.run("auto", "silent", "burst", "4800", **device)
    choice = run.stderr[:1]
    del run.stderr[:1]
    runs.check("auto takes windows on Wine's null device", reported(run, "windows") + (
        [] if choice == ["sound: auto output: windows"] and run.value("ACTIVE") == ["1"] else [f"said {choice}"]))


def repeated_burst(runs):
    bad = []
    for _ in range(0, REPEAT_RUNS, REPEAT_AT_ONCE):
        for started in [runs.start("auto", ["burst", "4800"]) for _ in range(REPEAT_AT_ONCE)]:
            try:
                bad += sent_in_order(started.finish(), 4800)
            except RuntimeError as error:
                bad.append(str(error)[-300:])
    return bad
