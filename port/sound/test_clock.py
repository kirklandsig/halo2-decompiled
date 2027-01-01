"""Test the device clock in mixer.c and the lifetimes of outputs and threads.
Start with clock_part for playback between game calls and clock_edges_part for wave files,
room decay and clock jumps. See order_part and order_wave_part for three successive devices
using a host output or a single wave file.
"""
import array
from itertools import accumulate
import re

from test_bench import wave_data, wave_samples
from test_outputs import ENDED, OPENED
from test_queue import reported, split_dry_spells
from test_runs import (
    FRAMES_PER_MS, FRAMES_PER_SECOND, STEREO_FRAME_BYTES, first_difference, hold_up_problems, hold_up_text,
    wrapped_product_modulo)

# clock_test.c plays three known sounds. Each pause between work calls exceeds the default queue's lead.
# The clock thread must keep the sound playing. In this run only the game's work call may deliver packet callbacks.
PAUSES_MS = "1500,3000,2500,1500,500"
PAUSES = len(PAUSES_MS.split(","))
CUT_PREFIX_FRAMES = 10  # identify a cut sound by its first ten frames
# Completion counts before and after the third work call following a pause, then the packet numbers in order.
CALLBACKS = ["0", "4", "1", "2", "3", "4"]
CLOCK_MOST_CPU = 0.02       # the Linux clock thread must use less than this share of one CPU
WHOLE_QUEUE_MS = "8000"     # a queue that keeps everything without the clock
ROOMS_LAST_S = 10           # the end of the rooms' run, which must be silent and cheap
JUMP_MOST_S = 60  # most_elapsed_s in mixer.c
JUMP_MOST_FRAMES = JUMP_MOST_S * FRAMES_PER_SECOND


def stereo_frames(data):
    """Count complete stereo frames in a byte string."""
    return len(data) // STEREO_FRAME_BYTES


def stereo_sound(count, left, right):
    """COUNT frames, by two functions of the frame's number (in 32 bits, as the test programs work them out)"""
    samples = array.array("h", bytes(STEREO_FRAME_BYTES * count))
    samples[0::2] = array.array("h", (left(i) for i in range(count)))
    samples[1::2] = array.array("h", (right(i) for i in range(count)))
    return samples.tobytes()


def clock_sounds():
    """The three sounds of clock_test.c"""
    return {"the 2 s buffer": stereo_sound(96000, lambda i: 1000 + wrapped_product_modulo(i, 7919, 20000),
                                                  lambda i: -(1000 + wrapped_product_modulo(i, 104729, 16000))),
            "the stream's four packets": stereo_sound(96000, lambda i: -(2000 + wrapped_product_modulo(i, 3571, 15000)),
                                                             lambda i: 2000 + wrapped_product_modulo(i, 65537, 12000)),
            "the 1 s buffer": stereo_sound(48000, lambda i: 3000 + wrapped_product_modulo(i, 48611, 9000),
                                                  lambda i: 3000 + wrapped_product_modulo(i, 86243, 10000))}


def sound_offset(data, sound, start=0):
    """Find SOUND at a four-byte frame boundary. START and the result are byte offsets. Return -1 if absent."""
    at = data.find(sound, start)
    while at >= 0 and at % STEREO_FRAME_BYTES:
        at = data.find(sound, at + 1)
    return at


def sound_problems(data):
    """Return playback problems and the number of sounds missing a complete copy.
    Check the order only if every sound appears whole exactly once.
    A duplicate or a change of order alone does not count as a cut.
    """
    problems, places = [], []
    incomplete = 0
    sounds = clock_sounds()
    if len(sounds) != 3:
        raise RuntimeError("expected two buffers and a packet stream")
    for name, sound in sounds.items():
        places.append(sound_offset(data, sound))
        if places[-1] < 0:
            incomplete += 1
            start = data.find(sound[:CUT_PREFIX_FRAMES * STEREO_FRAME_BYTES])
            whole = first_difference(data[start:], sound) if start >= 0 else 0
            problems.append(f"{name} not whole ({whole} of {stereo_frames(sound)} frames)")
        elif sound_offset(data, sound, places[-1] + 1) >= 0:
            problems.append(f"{name} twice")
    if not problems and places != sorted(places):
        problems.append("the sounds out of order")
    return problems, incomplete


def clock_part(bench, check):
    """Each output with the clock, and the first one without it through the default and through a long queue"""
    bench.program("clock_test")
    without = {"HALO2_PORT_SOUND_TICK_MS": "0"}

    def play(output, **settings):
        return bench.start("clock_test", ["play", PAUSES_MS], HALO2_PORT_SOUND_OUTPUT=output, **settings)

    first = bench.outputs[0]
    going = {kind: play(kind) for kind in bench.outputs}
    going["dry"], going["whole"] = play(first, **without), play(first, HALO2_PORT_SOUND_QUEUE_MS=WHOLE_QUEUE_MS, **without)
    runs = {name: started.finish() for name, started in going.items()}
    without_clock = runs["whole"]  # the long queue keeps the same work for the CPU comparison
    for kind in bench.outputs:
        run, spells = runs[kind], runs[kind].spells(kind)
        wall_us, frames = run.number("WALL_US"), stereo_frames(run.data)
        playback, _ = sound_problems(run.data)
        problems = pause_problems(run, moved=PAUSES) + playback + hold_up_problems(spells) + \
            run.pace_problems() + reported(run, kind)
        # At least 95% of the elapsed time, including the open and close.
        if frames < wall_us * FRAMES_PER_MS // 1000 * 95 // 100:
            problems.append(f"{frames} frames taken in {wall_us // 1000} ms")
        cost = f"the process {run.cpu_us // 1000} ms of CPU against {without_clock.cpu_us // 1000} without the clock"
        if bench.system == "linux":
            thread = run.value("CLOCK_THREAD")
            share = int(thread[0]) / wall_us if thread != ["none"] else 1
            cost += f", its thread {share:.2%} of one CPU"
            if share >= CLOCK_MOST_CPU:
                problems.append(f"the clock's thread: {thread}")
        check(f"{kind} through the default queue, the game's calls {PAUSES_MS} ms apart ({frames} frames, "
              f"{hold_up_text(spells)}, the three sounds whole, completions at the game's work call only, its longest "
              f"{run.number('WORK_US')} us against {without_clock.number('WORK_US')} without the clock; {cost})", problems)
    # Without the clock the default queue has to run dry: at least PAUSES - 2 long dry spells, some frames dropped and
    # two problems with the sounds. The host counts gaps only after its first write, which can come
    # after the first pause. If the queue and host hold 300 ms between them, the last 500 ms pause
    # leaves just the 200 ms threshold for a long gap.
    run = runs["dry"]
    long_ones, _ = split_dry_spells(run.spells(first))
    problems, incomplete = sound_problems(run.data)
    dropped = run.counts(first)[1]
    check(f"{first} without the clock runs dry at the pauses ({len(long_ones)} long dry spells, {dropped} frames dropped, "
          f"{incomplete} of 3 sounds cut)", pause_problems(run) +
          (["it does not"] if len(long_ones) < PAUSES - 2 or not dropped or len(problems) < 2 else []))
    playback, _ = sound_problems(without_clock.data)
    check(f"{first} without the clock through a {WHOLE_QUEUE_MS} ms queue keeps the sounds whole",
          pause_problems(without_clock) + playback)


def pause_problems(run, moved=0):
    """Return problems with clock progress and packet completions.
    MOVED is the number of pauses during which the device must render without a game call.
    Check the completion counts before and after the work call and the order of the packets.
    """
    problems = [line for line in run.stdout if line.startswith("FAIL ")]
    if run.value("MOVED") != [str(moved), str(PAUSES)]:
        problems.append(f"the device rendered with no call over {run.value('MOVED')} pauses")
    if run.value("CALLBACKS") != CALLBACKS:
        problems.append(f"completions delivered (before, after the work call, order) {run.value('CALLBACKS')}")
    return problems


def clock_edges_part(bench, check):
    """A wave file, rooms left to decay, and a clock that jumps"""
    bench.program("clock_test")
    wave = bench.folder / "clock.wav"
    run = bench.start("clock_test", ["play", PAUSES_MS], HALO2_PORT_SOUND_WAV=str(wave)).finish()
    data = wave_data(wave)
    wave.unlink()
    playback, _ = sound_problems(data)
    problems = pause_problems(run) + playback
    if run.value("CLOCK_THREAD") != ["none"] or run.value("LIVE") != ["0"]:
        problems.append("there is a clock thread")
    check(f"a wave file keeps the game's pace (no clock thread, the three sounds whole, {stereo_frames(data)} frames)", problems)
    # a tail left to decay goes exactly silent, and then costs no more than with sound going in, however the highs decay
    for highs, ratio in (("-300", "0.83"), ("0", "1"), ("-3000", "0.5")):
        text = bench.run([bench.programs["clock_test"], "rooms", highs, ratio])
        loud_ns, last_ns, sounding, silent = map(int, re.search(r"^ROOMS (\d+) (\d+) (\d+) (\d+)$", text, re.M).groups())
        check(f"the rooms' tails go silent and then cost no more (highs {highs}, their decay {ratio}; 2 s of sound into both "
              f"rooms, then 30 s of none: {loud_ns} ns a frame with sound, {last_ns} over the last {ROOMS_LAST_S} s, the last "
              f"{silent / FRAMES_PER_SECOND:.1f} s exactly zero)",
              ([f"{sounding} frames of the last {ROOMS_LAST_S} s not silent"] if sounding else []) +
              (["no audible tail"] if silent >= 30 * FRAMES_PER_SECOND else []) +
              (["they cost more"] if last_ns > loud_ns else []))
    # With the live output's clock ticking (10 ms by default), the mixer skips jumps longer than two seconds.
    # WANTED: the frames rendered for the jump and for the next 10 ms, then whether the 2 s sound and a looped one still play
    for label, settings, wanted, text in (
            ("no output", {}, [JUMP_MOST_FRAMES, 480, 0, 1], f"renders {JUMP_MOST_S} s of sound and goes on"),
            ("an output playing", {"HALO2_PORT_SOUND_OUTPUT": "alsa"}, [0, 480, 1, 1],
             "renders none of it, and every sound goes on from where it was")):
        found = [int(word) for word in bench.start("clock_test", ["jump"], **settings).finish().value("JUMP")]
        check(f"a jump of eight hours, {label}: {text} (24 voices, {found[4]} us)", [] if found[:4] == wanted else
              [f"frames after the jump, 10 ms later, a 2 s sound's status, a looped one's {found[:4]}"])


# order_test.c makes the device three times. The first plays a long sound and is released 0.5 s in, the second plays a short
# one whole, the third is left to the program's end. The output opens and closes with each device. Only live output
# should raise the thread count. Each device's frames are silence until its sound starts, then the sound sample for sample.
DEVICES = 3
LEAST_CUT_S = {1: 0.45, 3: 0.35}    # how much of a sound that is cut must have played
# A live output must cover at least 95% of the session and may exceed it by up to 100 ms.
LEAST_SHARE, SLACK_US = 0.95, 100000


def order_sounds():
    """The three sounds of order_test.c"""
    return {1: stereo_sound(192000, lambda i: 1500 + wrapped_product_modulo(i, 6007, 18000),
                                    lambda i: -(1500 + wrapped_product_modulo(i, 92821, 14000))),
            2: stereo_sound(24000, lambda i: -(2500 + wrapped_product_modulo(i, 4099, 13000)),
                                   lambda i: 2500 + wrapped_product_modulo(i, 77003, 11000)),
            3: stereo_sound(192000, lambda i: 3500 + wrapped_product_modulo(i, 52361, 8000),
                                    lambda i: 3500 + wrapped_product_modulo(i, 81019, 9000))}


def silence_end(data, start=0):
    """Return the byte offset of the first frame from START on that is not silent, or the end of the data."""
    end = len(data) - len(data[start:].lstrip(b"\0"))
    return end - (end - start) % STEREO_FRAME_BYTES


def device_problems(data, number, sound):
    """One device's frames: (problems, frames of its sound). The first and the third sound are cut"""
    rest = data[silence_end(data):]
    same = first_difference(rest, sound)
    if number == 2:
        whole = same == stereo_frames(sound) and not rest[len(sound):].strip(b"\0")
        return [] if whole else [f"device 2: {same} frames of its sound, then others"], same
    minimum = LEAST_CUT_S[number] * FRAMES_PER_SECOND
    valid_cut = same == stereo_frames(rest) and minimum <= same < stereo_frames(sound)
    if valid_cut:
        return [], same
    return [f"device {number}: {same} matching frames out of {stereo_frames(rest)} frames after the silence"], same


def split_devices(data):
    """Split the wave data at the end of the first sound and the start of the third.
    Assign all silence between the second and third sounds to the second device.
    """
    sounds = order_sounds()
    start = silence_end(data)
    first = start + STEREO_FRAME_BYTES * first_difference(data[start:], sounds[1])
    second = data.find(sounds[2], first)
    if second < 0:
        return [data[:first], data[first:], b""]
    third = silence_end(data, second + len(sounds[2]))
    return [data[:first], data[first:third], data[third:]]


def threads_match(threads, live):
    """Return true if the first and third devices have the same thread count
    and the count rises from the initial count exactly when the output is live.
    Also return true if the host cannot report any of the three counts."""
    before, first, third = threads
    if first != third:
        return False
    if before == first == third == "none":  # the host cannot count threads
        return True
    started_threads = int(first) > int(before)
    return started_threads == live


def order_problems(run, devices, live):
    """What is wrong with a run of order_test, and its figures in words. DEVICES: each one's frames. LIVE: a host's output"""
    lines = {tuple(line.split()[:2]): line.split()[2:] for line in run.stdout}
    opens, releases = ([lines.get((word, str(k)), ["?", "0"]) for k in range(1, DEVICES + 1)] for word in ("OPEN", "RELEASED"))
    problems = []
    if any(line[0] != str(int(live)) for line in opens) or run.value("EXTRA") != [str(int(live))]:
        problems.append(f"output open {opens}, after a second reference {run.value('EXTRA')}")
    if any(line[0] != "0" for line in releases[:2]):
        problems.append(f"an output still open after a release: {releases[:2]}")
    threads = [lines[("THREADS", when)][0] for when in ("before", "first", "third")]
    if not threads_match(threads, live):
        problems.append(f"threads before the first device, with it and with the third: {threads}")
    played = []
    sounds = order_sounds()
    if sorted(sounds) != list(range(1, DEVICES + 1)):
        raise RuntimeError("expected a reference sound for each device")
    for number, data in enumerate(devices[:DEVICES], 1):
        found, count = device_problems(data, number, sounds[number])
        problems += found
        played.append(count)
        us = int(lines.get(("SESSION", str(number)), ["0"])[0])
        frames = stereo_frames(data)
        if live and not LEAST_SHARE * us * FRAMES_PER_MS // 1000 <= frames <= (us + SLACK_US) * FRAMES_PER_MS // 1000:
            problems.append(f"device {number}: {frames} frames in its {us // 1000} ms")
    if len(devices) != DEVICES:
        problems.append(f"{len(devices)} devices")
    return problems, (f"{' + '.join(map(str, played))} frames of the three sounds (cut, whole, cut) in "
                      f"{' + '.join(str(stereo_frames(data)) for data in devices)}, opens "
                      f"{'/'.join(str(int(line[1]) // 1000) for line in opens)} ms, releases "
                      f"{' and '.join(str(int(line[1]) // 1000) for line in releases[:2])} ms, threads {'/'.join(threads)}")


def device_offsets(totals):
    """Return byte offset zero and the offset just past each device's frames."""
    return [frames * STEREO_FRAME_BYTES for frames in accumulate(totals, initial=0)]


def order_part(bench, check):
    """Check three device lifetimes with auto, then with each output that auto does not select."""
    bench.program("order_test")
    auto = "pulse" if bench.system == "linux" else "windows"
    going = [("auto", auto)] + [(kind, kind) for kind in bench.outputs if kind != auto]
    going = [(output, kind, bench.start("order_test", [], HALO2_PORT_SOUND_OUTPUT=output, SOUND_STAND_IN_APPEND="1"))
             for output, kind in going]
    for output, kind, started in going:
        run = started.finish()
        problems = []
        if output == "auto":
            said = [line for line in run.stderr if line.startswith("sound: auto output: ")]
            run.stderr = [line for line in run.stderr if line not in said]
            problems += [] if said == [f"sound: auto output: {kind}"] else [f"auto said {said}"]
        # The three devices share one recording. Each device's close line gives the frames it took, which is where to cut.
        close = ENDED[kind][-1].split()[0]
        calls = run.plain_calls()
        totals = [int(call.split()[1]) for call in calls if re.fullmatch(close + r" \d+", call)]
        if calls != [call.format(n) for n in totals for call in OPENED[kind] + ENDED[kind]]:
            problems.append(f"calls {calls[:12]}")
        ends = device_offsets(totals)
        if ends[-1] != len(run.data):
            problems.append(f"{stereo_frames(run.data)} frames taken, the close lines give {totals}")
        found, words = order_problems(run, [run.data[a:b] for a, b in zip(ends, ends[1:])], True)
        spells = run.spells(kind)
        check(f"{kind}{' (auto, said once)' if output == 'auto' else ''}, three devices ({words}, {hold_up_text(spells)})",
              problems + found + run.pace_problems(DEVICES) + hold_up_problems(spells) + reported(run, kind))


def order_wave_part(bench, check):
    """Check that successive devices write their frames in order to one wave file without starting a thread.
    Also check that a failed open leaves the next device free to append to the file."""
    bench.program("order_test")
    wave = bench.folder / "order.wav"
    run = bench.start("order_test", [], HALO2_PORT_SOUND_WAV=str(wave)).finish()
    problems, words = order_problems(run, split_devices(wave_data(wave)), False)
    wave.unlink()
    check(f"a wave file keeps the three devices' frames one after another ({words}, no thread)",
          problems + [f"said {line}" for line in run.stderr])
    # Each call to record in wave_file_test.c prepares 256 frames with its number in every sample.
    # The second cannot open the file, so only blocks 1 and 3 reach it.
    bench.program("wave_file_test", ("wave_file",))
    run = bench.start("wave_file_test", [wave, bench.folder / "aside.wav"]).finish()
    opened, frames = run.value("OPENED"), wave_samples(wave)
    wave.unlink()
    problems = [] if opened == ["1", "0", "1"] else [f"opened {opened}"]
    problems += [] if frames == [(1, 1)] * 256 + [(3, 3)] * 256 else [f"{len(frames)} frames, {frames[:1]} to {frames[-1:]}"]
    problems += [] if run.stderr == ["sound: could not open wave output, using silence"] else [f"said {run.stderr}"]
    check("after a failed open, the next device appends to the first block in the wave file", problems)
