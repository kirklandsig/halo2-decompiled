"""Six speakers, and the question to the host how many it has. surround_test.c plays six known sounds, each on the bin of one
speaker, and prints what the device answers to the game's question for its speakers."""
import array

from test_bench import wave_data
from test_runs import wrapped_product_modulo

SOUND_FRAMES = 24000
SURROUND_FLAG, SURROUND_LOW_WORD = 0x10000, 2
ANSWER = {2: "SPEAKERS 0 0", 6: f"SPEAKERS 0 {SURROUND_FLAG | SURROUND_LOW_WORD}"}
SIX = tuple(range(6))
# The output channel at each position in ALSA's fallback order is front left, front right, rear left,
# rear right, center and low frequency.
KERNEL_ORDER = (0, 1, 4, 5, 2, 3)

# The opening calls below use each stand-in's field order.
# ALSA gives format (2 for signed 16-bit little-endian samples), access (3 for interleaved writes),
# channels, frames per second, permission to resample and latency in microseconds.
# PulseAudio gives the application, device and stream names, format (3 for signed 16-bit
# little-endian samples), frames per second, channels, channel map and target buffer size in bytes.
# Windows gives the format tag (1 for PCM or 65534 for the extended format), channels,
# frames per second, bytes per second, bytes per frame, bits per sample and extra format bytes.
# The device number stands before them (4294967295 for the default device). The "extended" line
# gives the valid bits, the speaker mask (63 for the six) and the PCM identifier.
ALSA_PAIR_OPENED = "shape 2 3 2 48000 1 100000"
ALSA_SIX_OPENED = "shape 2 3 6 48000 1 100000"
PULSE_OPENED = "play Halo 2|-|Game sound 3 48000 "
PULSE_PAIR_OPENED = PULSE_OPENED + "2 - 19200"
PULSE_SIX_OPENED = PULSE_OPENED + "6 map6:1,2,3,7,5,6 57600"
WINDOWS_PAIR_OPENED = "1 2 48000 192000 4 16 0"
WINDOWS_SIX_OPENED = "65534 6 48000 576000 12 16 22"


def answer_problems(lines, channels):
    """Return no problems if the program printed one SPEAKERS line and it holds the answer for CHANNELS.
    Otherwise return one problem with the SPEAKERS lines it printed."""
    said = [line for line in lines if line.startswith("SPEAKERS ")]
    return [] if said == [ANSWER[channels]] else ["the speaker answer was " + " | ".join(said)]


def speaker_sound(c):
    """surround_test.c's sound C"""
    step, sign = 7919 + 104729 * c, -1 if c % 2 else 1
    return array.array("h", (sign * (1000 * (c + 1) + wrapped_product_modulo(i, step, 3000))
                             for i in range(SOUND_FRAMES)))


def first_nonzero(samples):
    """Return the first nonzero sample's index, or the length for silence."""
    return next((i for i, v in enumerate(samples) if v), len(samples))


def speaker_problems(data, order=SIX):
    """Each of the six channels, at the place ORDER gives it in a frame, has its bin's sound and nothing else"""
    samples, problems = array.array("h", data), []
    for place, c in enumerate(order):
        channel = samples[place::6]
        start = first_nonzero(channel)
        if channel[start:start + SOUND_FRAMES] != speaker_sound(c) or any(channel[start + SOUND_FRAMES:]):
            problems.append(f"channel {place} has not the sound of bin {c} alone")
    return problems


def pair_problems(data):
    """A stereo stream at least as long as the sound, and not silent"""
    return [] if len(data) % 4 == 0 and len(data) >= 4 * SOUND_FRAMES and any(data) else [f"no stereo sound ({len(data)} bytes)"]


def speakers_part(bench, check):
    """Six speakers asked for: each bin has a channel of its own, which every output takes in its own order"""
    bench.program("surround_test")
    six = {"HALO2_PORT_SOUND_CHANNELS": "6"}
    # alsa.c first asks the device how many channels it has itself. The stand-in says two unless it is told otherwise, and
    # the six would be played as two. So here it says from 2 to 8.
    has_six = {"alsa": {"SOUND_STAND_IN_SPEAKERS": "2-8"}}
    going = {kind: bench.start("surround_test", ["speakers"], HALO2_PORT_SOUND_OUTPUT=kind, **six, **has_six.get(kind, {}))
             for kind in bench.outputs}
    for kind, order, opened, how in (
            ("alsa", KERNEL_ORDER, [ALSA_SIX_OPENED], "in its own order"),
            ("pulse", SIX, [PULSE_SIX_OPENED], "with the map of the six"),
            ("windows", SIX, ["open 4294967295 " + WINDOWS_SIX_OPENED, "extended 16 63 01000000-00001000800000aa00389b71"],
             "in the extended format, with the mask of the six")):
        if kind in going:
            run = going[kind].finish()
            problems = answer_problems(run.stdout, 6) + speaker_problems(run.data, order) + run.said()
            for line in opened:
                if not any(call.startswith(line) for call in run.calls):
                    problems.append("opened with " + " | ".join(run.calls[:4]))
            check(f"{kind} takes six channels {how}, each bin's samples in its channel", problems)


def speaker_files_part(bench, check):
    """The same into wave files: six channels, and the pair for a setting that is neither 2 nor 6"""
    bench.program("surround_test")
    for channels, setting, said, label in (
            (6, "6", [], f"a wave file of the extended format, each bin's {SOUND_FRAMES} samples in its own channel"),
            (2, "5", ["sound: HALO2_PORT_SOUND_CHANNELS=5 is not 2 or 6, using 2"], "another setting gives the pair, said once")):
        wave = bench.folder / f"speakers-{channels}.wav"
        run = bench.start("surround_test", ["speakers"], HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS=setting).finish()
        data = wave_data(wave, channels)
        wave.unlink()
        problems = answer_problems(run.stdout, channels) + (speaker_problems(data) if channels == 6 else pair_problems(data))
        check(label, problems + ([] if run.stderr == said else ["said " + " | ".join(run.stderr)]))


# With HALO2_PORT_SOUND_CHANNELS unset or auto an output asks its host for its speakers before it opens: pulse.c the server
# for its default sink's channel map, alsa.c the device for its channels and its maps, output_windows.c the system for its
# default device's format. The stand-ins answer by SOUND_STAND_IN_SPEAKERS and list each step.
# The steps hold each system's own numbers. PulseAudio's "connect" gives the server (- for the default), the application's
# name, the flags (1: start no server) and the spawn functions (- for none). ALSA's "open" gives the device, the direction
# (0 for playback) and the mode (131073 is 0x20001: do not wait, and do not convert channels). On Windows "setup" ends with
# the threading model (0 for multithreaded). "make" gives the class, the interface and 23 for any place that the object may
# come from. "default device" gives the direction (0 for output) and the role (0 for console).
HOST_SPEAKERS_SAID = "sound: {} output: the host has six speakers, using 6 channels"
PULSE_ASKED = ["connect -|Halo 2 1 -", "sink @DEFAULT_SINK@", "operation unref", "disconnect", "context unref", "loop free"]
PULSE_UNANSWERED = ["connect -|Halo 2 1 -", "disconnect", "context unref", "loop free"]
SERVER_SILENT = "sound: pulse output: the sound server does not answer"
ALSA_OPEN_ASKED = "open default 0 131073"


def alsa_asked(fewest, most, maps, looked):
    """The steps of the question to the kernel library: the device opened without channel conversion, its channels, its maps
    when the answer needs them, and all given back"""
    steps = [ALSA_OPEN_ASKED, "shape new", f"channels {fewest}-{most}, {maps} maps"]
    if looked:
        steps += [f"maps {maps}"] + (["maps free"] if maps else [])
    return steps + ["shape free", "close"]


# Each case gives the label, settings, channel count, bin at each position in a six-channel frame,
# query steps (None means no query), expected messages and expected opening call.
# SOUND_STAND_IN_SPEAKERS uses the host's own numbers. Each pair lists left before right.
# PulseAudio uses 1,2 for front, 3 for center, 7 for low frequency, 5,6 for rear and 10,11 for sides.
# ALSA gives the channel range followed by maps separated by slashes. It uses 3,4 for front,
# 5,6 for rear, 7 for center, 8 for low frequency and 9,10 for sides.
# Windows gives the channel count and a hexadecimal speaker mask separated by a colon.
HOST_SPEAKER_CASES = (
    ("pulse: a sink of the six speakers", {"HALO2_PORT_SOUND_OUTPUT": "pulse", "SOUND_STAND_IN_SPEAKERS": "1,2,3,7,5,6"},
     6, SIX, PULSE_ASKED, [HOST_SPEAKERS_SAID.format("pulse")],
     PULSE_SIX_OPENED),
    ("auto (the server first, the setting auto): a sink with a side pair",
     {"HALO2_PORT_SOUND_OUTPUT": "auto", "HALO2_PORT_SOUND_CHANNELS": "auto", "SOUND_STAND_IN_SPEAKERS": "1,2,3,7,10,11"},
     6, SIX, PULSE_ASKED, ["sound: auto output: pulse", HOST_SPEAKERS_SAID.format("pulse")],
     PULSE_SIX_OPENED),
    ("pulse: a stereo sink", {"HALO2_PORT_SOUND_OUTPUT": "pulse", "SOUND_STAND_IN_SPEAKERS": "1,2"},
     2, None, PULSE_ASKED, [], PULSE_PAIR_OPENED),
    ("pulse: four speakers, no center or low frequency",
     {"HALO2_PORT_SOUND_OUTPUT": "pulse", "SOUND_STAND_IN_SPEAKERS": "1,2,5,6"},
     2, None, PULSE_ASKED, [], PULSE_PAIR_OPENED),
    ("pulse: a server that never answers (the question gives up)",
     {"HALO2_PORT_SOUND_OUTPUT": "pulse", "SOUND_STAND_IN_SPEAKERS": "never"},
     2, None, PULSE_UNANSWERED, [], PULSE_PAIR_OPENED),
    ("pulse: the setting 2 is not asked",
     {"HALO2_PORT_SOUND_OUTPUT": "pulse", "HALO2_PORT_SOUND_CHANNELS": "2", "SOUND_STAND_IN_SPEAKERS": "1,2,3,7,5,6"},
     2, None, None, [], PULSE_PAIR_OPENED),
    ("pulse: the setting 6 is not asked",
     {"HALO2_PORT_SOUND_OUTPUT": "pulse", "HALO2_PORT_SOUND_CHANNELS": "6", "SOUND_STAND_IN_SPEAKERS": "1,2"},
     6, SIX, None, [], PULSE_SIX_OPENED),
    ("alsa: a card that can carry six, with a map of the six",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "2-8/3,4/3,4,5,6,7,8"},
     6, KERNEL_ORDER, alsa_asked(2, 8, 2, True), [HOST_SPEAKERS_SAID.format("alsa")], ALSA_SIX_OPENED),
    ("alsa: a surround device in its own order (front pair, center, low frequency, rear pair)",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "6-6/3,4,7,8,5,6"},
     6, SIX, alsa_asked(6, 6, 1, False), [HOST_SPEAKERS_SAID.format("alsa")],
     ALSA_SIX_OPENED),
    ("alsa: a side pair, center and low frequency first",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "2-8/3,4/7,8,3,4,9,10"},
     6, (2, 3, 0, 1, 4, 5), alsa_asked(2, 8, 2, True), [HOST_SPEAKERS_SAID.format("alsa")],
     ALSA_SIX_OPENED),
    ("alsa: a device of two (the mixing device's own channels)",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "2-2"},
     2, None, alsa_asked(2, 2, 0, False), [], ALSA_PAIR_OPENED),
    ("alsa: can carry six, offers no map",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "2-8"},
     2, None, alsa_asked(2, 8, 0, True), [], ALSA_PAIR_OPENED),
    ("alsa: the way to a sound server, which takes any number of channels",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "1-64/2/3,4/3,4,5,6,7,8"},
     2, None, alsa_asked(1, 64, 3, False), [], ALSA_PAIR_OPENED),
    ("alsa: a studio's interface of ten channels and no fewer",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "10-10"},
     2, None, alsa_asked(10, 10, 0, True), [], ALSA_PAIR_OPENED),
    ("alsa: a busy device gives no answer",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "fail"},
     2, None, [ALSA_OPEN_ASKED], [], ALSA_PAIR_OPENED),
    ("auto: the server refuses, the kernel library is asked next",
     {"HALO2_PORT_SOUND_OUTPUT": "auto", "SOUND_STAND_IN_REFUSE": "pulse",
      "SOUND_STAND_IN_SPEAKERS": "2-8/3,4,5,6,7,8"},
     6, KERNEL_ORDER, PULSE_UNANSWERED + alsa_asked(2, 8, 1, True),
     ["sound: auto output: alsa", HOST_SPEAKERS_SAID.format("alsa")], ALSA_SIX_OPENED),
    # The stand-in's open would succeed here. Auto skips a server that
    # did not answer the speaker query to avoid waiting for it again.
    ("auto: the server takes the connection and never answers, the card plays",
     {"HALO2_PORT_SOUND_OUTPUT": "auto", "SOUND_STAND_IN_SPEAKERS": "never"},
     2, None, PULSE_UNANSWERED + alsa_asked(0, 0, 0, False), [SERVER_SILENT, "sound: auto output: alsa"],
     ALSA_PAIR_OPENED),
)
COMPONENT_MAKE = ("make bcde0395-e52f-467c-8e3d-c4579291692e a95664d2-9614-4f35-a746-de8db63617e6 23 -")
COMPONENT_ASKED = ["setup - 0", COMPONENT_MAKE, "default device 0 0",
                   "activate 1cb9ad4c-dbfa-4c32-b178-c2f568a703b2 23 -", "mix format", "free format",
                   "release client 0", "release device 0", "release list 0", "let go: 0 objects, 0 formats left"]
WINDOWS_SPEAKER_CASES = (
    ("windows: the six speakers (front, center, low frequency, rear)", {"SOUND_STAND_IN_SPEAKERS": "6:3f"}, 6, SIX,
     COMPONENT_ASKED, [HOST_SPEAKERS_SAID.format("windows")], WINDOWS_SIX_OPENED),
    ("windows: the six with a side pair", {"SOUND_STAND_IN_SPEAKERS": "6:60f"}, 6, SIX, COMPONENT_ASKED,
     [HOST_SPEAKERS_SAID.format("windows")], WINDOWS_SIX_OPENED),
    ("windows: the stereo pair", {"SOUND_STAND_IN_SPEAKERS": "2:3"}, 2, None, COMPONENT_ASKED, [], WINDOWS_PAIR_OPENED),
    ("windows: no default device", {"SOUND_STAND_IN_SPEAKERS": "none"}, 2, None,
     ["setup - 0", COMPONENT_MAKE, "default device 0 0", "release list 0", "let go: 0 objects, 0 formats left"], [],
     WINDOWS_PAIR_OPENED),
)


def host_speakers_part(bench, check):
    """What each answer of a host gives: the channels, what the game is told, and a question that gave everything back"""
    bench.program("surround_test")
    cases = [(*case, bench.start("surround_test", ["speakers"], **case[1]))
             for case in (HOST_SPEAKER_CASES if bench.system == "linux" else WINDOWS_SPEAKER_CASES)]
    for label, _, channels, order, steps, said, opened, started in cases:
        run = started.finish()
        problems = answer_problems(run.stdout, channels)
        problems += speaker_problems(run.data, order) if channels == 6 else pair_problems(run.data)
        if run.asked != steps:
            problems.append("asked " + (" | ".join(run.asked) if run.asked is not None else "nothing"))
        if not any(opened in call for call in run.calls):
            problems.append("opened with " + " | ".join(run.calls[:4]))
        if run.said() != said:
            problems.append("said " + " | ".join(run.stderr))
        check(f"{label}: {'six channels' if channels == 6 else 'the pair'}", problems)
