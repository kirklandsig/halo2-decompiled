#!/usr/bin/env python3
"""Build the unchanged port/sound device as a static library for macOS arm64 and run its tests.

    python3 -B port/macos/sound/build.py [build] [outputs] [coreaudio] [device] [music]

Start at main, which runs the named steps or all five with no arguments.
outputs tests the queue with Linux output libraries replaced by stand-ins.
coreaudio tests the Mac output with its own stand-in. device runs the sound suite with host-width pointers.
music checks the FFmpeg record layouts and compares decoded samples.

Output goes to build/port/macos-sound. The tests need no game image or game data.
They run one at a time with stand-in audio devices. silent_program checks each test executable before it runs.
Failures are printed and need not give a nonzero exit status."""
import functools
import os
from pathlib import Path
import struct
import subprocess
import sys
import threading

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOUND = ROOT / "port" / "sound"
OUT = ROOT / "build" / "port" / "macos-sound"
LLVM = Path("/opt/homebrew/opt/llvm@22/bin")
FFMPEG = Path("/opt/homebrew/opt/ffmpeg")
OUTPUT_RATE = 48000             # frames per second in outputs_test.c
# Match the gap test's two 100 ms writes in the burst and six-channel tests.
BURST_FRAMES = 2 * 4800
RESUME_WRITE_MS = 6000
# Allow the optional callback from waits_game.cpp to remain undefined in builds without the game.
NO_GAME = "-Wl,-U,_sound_game_update_waiting"
SDK = subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()
BASE = [str(LLVM / "clang"), "-isysroot", SDK]
HOST = BASE + ["-std=c99", "-O1", "-ffp-contract=off", "-fms-extensions", "-Wall", "-Wextra", "-Werror",
               "-Wno-unused-parameter", "-Wno-ignored-attributes", "-I" + str(ROOT / "port" / "platform"),
               "-I" + str(SOUND), "-I" + str(HERE), "-include", str(HERE / "darwin.h")]
DEVICE = ("buffer", "bus", "clock_follow", "common", "decoder", "device", "distortion", "ears", "effects",
          "environment", "filter", "host_output", "mixer", "modulation", "music", "music_linux", "output", "reverb",
          "routing", "samples", "stream", "sums", "voice_source", "waits", "wave_file")

sys.path.insert(0, str(SOUND))
from test import part_checks  # noqa: E402  (port/sound/test.py and its parts)
from test_bench import LIBRARY_SETTING, Bench  # noqa: E402
from test_clock import clock_part, order_part, order_wave_part  # noqa: E402
from test_levels import levels_part  # noqa: E402
from test_numbers import echo_part, full_scale_part, numbers_part  # noqa: E402
from test_positions import moving_part, positions_part, room_sends_part  # noqa: E402
from test_queue import FOLLOW_CASES, follow_check  # noqa: E402
from test_speakers import speaker_files_part, speakers_part  # noqa: E402
from test_threads import voices_part  # noqa: E402

# test.py's parts that run here. Clock edges, thread priorities and the rest ask for Linux or Windows.
DEVICE_PARTS = (("device clock", clock_part), ("device order", order_part), ("order in a wave file", order_wave_part),
                ("six speakers", speakers_part), ("speakers in wave files", speaker_files_part),
                ("positions", positions_part), ("room sends", room_sends_part), ("gliding gains", moving_part),
                ("gliding levels", levels_part), ("full scale", full_scale_part), ("the rooms' echo", echo_part),
                ("the game's numbers", numbers_part), ("voices", voices_part))
STAND_IN = BASE + ["-std=gnu99", "-O1", "-dynamiclib"]


def run(command, **kwargs):
    p = subprocess.run([str(c) for c in command], capture_output=True, text=True, errors="replace",
                       timeout=kwargs.pop("timeout", 120), **kwargs)
    if p.returncode:
        raise RuntimeError("$ " + " ".join(map(str, command)) + "\n" + (p.stdout + p.stderr)[-4000:])
    return p.stdout


def silent_program(path, stand_in=None):
    """PATH, but only if it names neither audio framework and links no audio library.
    A program with the CoreAudio output in it must name the stand-in."""
    data = Path(path).read_bytes()
    linked = run(["otool", "-L", path])
    if b"AudioToolbox.framework" in data or b"CoreAudio.framework" in data or "Audio" in linked.split(":", 1)[1]:
        raise RuntimeError(f"{path} could open a real audio device: not run")
    if (b"AudioQueueNewOutput" in data) != bool(stand_in) or (stand_in and str(stand_in).encode() not in data):
        raise RuntimeError(f"{path}: the CoreAudio output is not bound to the stand-in: not run")
    return path


class Finished:
    """Wait for the process here and save its result for the test bench's later call to finish()."""
    def __init__(self, started):
        limit = threading.Timer(120, started.process.kill)
        limit.start()
        try:
            self.run = started.finish()
        finally:
            limit.cancel()

    def finish(self):
        return self.run


def build_output_stand_in(folder, kind, runner):
    """Build the ALSA or PulseAudio stand-in and return its library path."""
    library = folder / f"stand_in_{kind}.dylib"
    runner(STAND_IN + ["-o", library, SOUND / f"outputs_test_{kind}.c"])
    return library


class MacBench(Bench):
    """The sound test's bench on a Mac: one program at a time, each checked (silent_program) before it can run.
    program ignores FILES and WRAP. start waits for completion."""
    out = OUT / "hostwidth"
    jobs = 1

    @functools.cached_property
    def stand_ins(self):
        return {LIBRARY_SETTING[kind]: str(build_output_stand_in(self.folder, kind, self.run))
                for kind in self.outputs}

    def program(self, name, files=None, wrap=()):
        if name not in self.programs:
            made, path = self.folder / (name + ".o"), self.folder / name
            self.run(self.host + ["-c", SOUND / (name + ".c"), "-o", made])
            self.run(BASE + [NO_GAME, "-o", path, made, *self.device])
            self.programs[name] = silent_program(path)

    def start(self, name, arguments, **settings):
        return Finished(super().start(name, arguments, **settings))


def compile_source(source, destination, extra=()):
    """Compile one sound source with its Mac headers and return the object path."""
    flags = [*HOST, *extra]
    if source.name == "music_linux.c":
        flags += ["-include", HERE / "music_names.h"]
    if source.name == "coreaudio.c":
        flags[flags.index("-std=c99")] = "-std=gnu11"  # Apple's headers
    run(flags + ["-c", source, "-o", destination])
    return destination


def compile_device(folder, extra=(), per_file=None, linux_outputs=False):
    """Return the device object paths. Apply EXTRA flags to all sources and PER_FILE flags by source stem.
    Select ALSA and PulseAudio for the Linux test fixtures, or CoreAudio for the Mac build."""
    folder.mkdir(parents=True, exist_ok=True)
    sources = {name: SOUND / (name + ".c") for name in DEVICE}
    if linux_outputs:  # the fixtures' stand-ins are ALSA and PulseAudio
        sources.update(alsa=SOUND / "alsa.c", pulse=SOUND / "pulse.c")
    else:
        sources["coreaudio"] = HERE / "coreaudio.c"
    sources["host_faults_darwin"] = HERE / "host_faults_darwin.c"

    objects = []
    for name, source in sources.items():
        flags = [*extra, *(per_file or {}).get(name, ())]
        if linux_outputs:
            flags.append("-DPORT_SOUND_LINUX_OUTPUTS")
        objects.append(compile_source(source, folder / (name + ".o"), flags))
    return objects


def build():
    objects = compile_device(OUT / "obj")
    library = OUT / "libport_sound.a"
    library.unlink(missing_ok=True)
    run([LLVM / "llvm-ar", "rcs", library] + objects)
    # Link every archive member into one test library to expose unresolved references.
    run(BASE + ["-dynamiclib", "-Wl,-force_load," + str(library), NO_GAME, "-o", OUT / "libport_sound_check.dylib"])
    names = run([LLVM / "llvm-nm", "--defined-only", "--extern-only", "--format=posix", library])
    entries = sorted({line.split()[0] for line in names.splitlines()
                      if line.startswith(("_IDirectSound", "_DirectSound", "_XAudio", "_WmaCreate"))})
    print(f"build: {len(objects)} objects, {library.relative_to(ROOT)}, links with nothing missing; "
          f"{len(entries)} game entry points, e.g. {entries[0]}")


def read_samples(record):
    """Read signed 16-bit samples, or return an empty tuple if the stand-in recorded nothing."""
    data = record.read_bytes() if record.exists() else b""
    return struct.unpack(f"<{len(data) // 2}h", data)


def frame_numbers(samples):
    """Recover the frame numbers outputs_test.c split across the left (low 15 bits) and right channels."""
    return [(samples[i] & 0x7fff) | (samples[i + 1] << 15) for i in range(0, len(samples), 2)]


def run_recording(program, arguments, env, record_setting, timeout):
    """Run one case with a fresh recording and return the process result and samples."""
    record = program.parent / "record.pcm"
    record.unlink(missing_ok=True)
    settings = {**env, record_setting: str(record)}
    result = subprocess.run([program, *arguments], env=settings, capture_output=True, text=True, timeout=timeout)
    return result, read_samples(record)


def outputs():
    """The queue (host_output.c) with the Linux outputs and their stand-ins, and follow_test.c's own clock."""
    out = OUT / "queue"
    out.mkdir(parents=True, exist_ok=True)
    objects = {}
    for source in ([SOUND / n for n in ("output.c", "wave_file.c", "host_output.c", "clock_follow.c", "pulse.c", "alsa.c",
                                        "outputs_test.c", "follow_test.c")] + [HERE / "host_faults_darwin.c"]):
        objects[source.stem] = out / (source.stem + ".o")
        compile_source(source, objects[source.stem], ["-DPORT_SOUND_LINUX_OUTPUTS"])
    driver, follow = out / "outputs_test", out / "follow_test"
    run(BASE + ["-o", driver] + [o for n, o in objects.items() if n != "follow_test"])
    run(BASE + ["-o", follow, objects["follow_test"], objects["clock_follow"], objects["host_faults_darwin"]])
    silent_program(driver)
    silent_program(follow)
    clean = {k: v for k, v in os.environ.items() if not k.startswith(("HALO2_PORT_SOUND", "SOUND_STAND"))}
    failed = 0
    for kind in ("alsa", "pulse"):
        library = build_output_stand_in(out, kind, run)
        env = dict(clean, HALO2_PORT_SOUND_OUTPUT=kind)
        env[LIBRARY_SETTING[kind]] = str(library)
        for label, arguments in ((f"burst {BURST_FRAMES}", ["burst", str(BURST_FRAMES)]), ("gap", ["gap"])):
            p, samples = run_recording(driver, arguments, env, "SOUND_STAND_IN_RECORD", 30)
            got = frame_numbers(samples)
            good = not p.returncode and got == list(range(BURST_FRAMES))
            failed += not good
            # The count includes every recorded frame. Only a pass guarantees the complete sequence.
            print(f"  {'PASS' if good else 'FAIL'} {kind} stand-in, {label}: "
                  f"{len(got)} of {BURST_FRAMES} frames in order")

    # Use the sound suite's clock tests for drift, sleep and changes in device latency.
    for case in FOLLOW_CASES:
        arguments = [str(x) for x in case[:3]] + ([case[3]] if case[3] else [])
        p = subprocess.run([follow, *arguments], env=clean, capture_output=True, text=True, timeout=240)
        label, problems = follow_check(*case, p.stdout)
        problems = [f"exit {p.returncode}"] if p.returncode else problems
        failed += bool(problems)
        print(f"  {'FAIL' if problems else 'PASS'} follow_test: {label}" + (f": {problems}" if problems else ""))
    print(f"outputs: {failed} failed")


def build_coreaudio_driver(out):
    """Build the driver and verify that it can load only the stand-in by default."""
    out.mkdir(parents=True, exist_ok=True)
    stand_in = out / "stand_in.dylib"
    run(BASE + ["-std=gnu11", "-O1", "-Wall", "-dynamiclib", HERE / "coreaudio_stand_in.c", "-o", stand_in,
                "-framework", "CoreFoundation"])
    objects = []
    for source in (SOUND / "output.c", SOUND / "wave_file.c", SOUND / "host_output.c", SOUND / "clock_follow.c",
                   SOUND / "outputs_test.c", HERE / "coreaudio.c", HERE / "host_faults_darwin.c"):
        extra = [f'-DPORT_COREAUDIO_STAND_IN="{stand_in}"'] if source.name == "coreaudio.c" else []
        objects.append(compile_source(source, out / (source.stem + ".o"), extra))
    program = out / "outputs_test"
    run(BASE + ["-o", program] + objects)
    silent_program(program, stand_in)
    return program, stand_in


def check_stereo(p, samples):
    """Check that every numbered frame played once, in order."""
    got = frame_numbers(samples)
    if p.returncode or "DONE" not in p.stdout:
        return f"exit {p.returncode}"
    if got != list(range(BURST_FRAMES)):
        return f"{len(got)} frames of {BURST_FRAMES}, or out of order"


def check_six(p, samples):
    """Check the length and the first four channels at selected frames of outputs_test.c's six-channel pattern.
    The stand-in also requires the requested 5.1 layout before accepting buffers."""
    if p.returncode or len(samples) != 6 * BURST_FRAMES:
        return f"exit {p.returncode}, {len(samples)} samples"
    for i in (0, 1, 101, BURST_FRAMES - 1):
        want = (i % 7000 if i % 100 else 20000, -(i % 5000), 3 * i % 4000, 12345)
        if samples[6 * i:6 * i + 4] != want:
            return f"frame {i}: {samples[6 * i:6 * i + 6]}"


def check_auto_channels(p, samples):
    """Check the announced channel count and recording length on a 5.1 device."""
    if "using 6 channels" not in p.stderr or len(samples) != 6 * BURST_FRAMES:
        return f"{len(samples)} samples"


def check_resumed(p, samples):
    """Allow gaps during device loss but require increasing frame numbers through the last frame."""
    got = frame_numbers(samples)
    if p.returncode or "DONE" not in p.stdout:
        return f"exit {p.returncode}"
    if "no sound device now" not in p.stderr or "a sound device opened" not in p.stderr:
        return "the loss or the return was not said"
    expected_frames = RESUME_WRITE_MS * OUTPUT_RATE // 1000
    if not got or got != sorted(set(got)) or got[-1] != expected_frames - 1:
        return f"{len(got)} frames, last {got[-1:]}"


def check_late_device(p, samples):
    """Check that a device appearing after startup was announced and played sound."""
    if p.returncode or "DONE" not in p.stdout or "a sound device opened" not in p.stderr or not samples:
        return f"exit {p.returncode}, {len(samples)} samples"


def check_silence(p, samples):
    """Require a successful exit and at least one message about falling back to silence."""
    if p.returncode or "unavailable, using silence" not in p.stderr:
        return f"exit {p.returncode}"


def coreaudio():
    """The CoreAudio output against a stand-in (order, stall, loss). Never the real device."""
    out = OUT / "coreaudio"
    program, stand_in = build_coreaudio_driver(out)
    clean = {k: v for k, v in os.environ.items() if not k.startswith(("HALO2_PORT_SOUND", "CA_STAND"))}
    base = dict(clean, HALO2_PORT_SOUND_OUTPUT="coreaudio", HALO2_PORT_SOUND_COREAUDIO_LIBRARY=str(stand_in))
    failed = 0

    def attempt(label, args, check, **env):
        """Report one case and count any error the check returns."""
        nonlocal failed
        p, samples = run_recording(program, args, dict(base, **env), "CA_STAND_IN_RECORD", 60)
        problem = check(p, samples)
        print(f"  {'FAIL' if problem else 'PASS'} {label}" + (f": {problem}\n{p.stdout}{p.stderr}" if problem else ""))
        for line in p.stderr.splitlines():
            print("        |", line)
        failed += bool(problem)

    print("coreaudio, stand-in:")
    attempt(f"{BURST_FRAMES:,} frames at once, each once and in order (stereo)",
            ["burst", str(BURST_FRAMES)], check_stereo)
    attempt("a 300 ms pause of the mixer: nothing lost", ["gap"], check_stereo)
    attempt("six channels, in order, layout tag asked for", ["six", str(BURST_FRAMES)], check_six,
            HALO2_PORT_SOUND_CHANNELS="6", CA_STAND_IN_NEED_LAYOUT="1")
    attempt("a 5.1 default device is asked and gets six", ["six", str(BURST_FRAMES)], check_auto_channels,
            CA_STAND_IN_SPEAKERS="6", HALO2_PORT_SOUND_CHANNELS="auto")
    attempt("the device stops answering after 0.5 s: reopened, plays on",
            ["steps", "open", f"write:{RESUME_WRITE_MS}", "close"], check_resumed, CA_STAND_IN_DIE_AFTER="50")
    attempt("no device at the start, one a second later", ["steps", "open", "write:3000", "close"],
            check_late_device, CA_STAND_IN_ABSENT="2")
    attempt("no library: said once, silence", ["burst", "480"], check_silence,
            HALO2_PORT_SOUND_COREAUDIO_LIBRARY=str(out / "none.dylib"))
    print(f"coreaudio: {failed} failed")


HOSTWIDTH = ["-DPORT_GAME_ADDRESS_H", "-include", str(HERE / "hostwidth.h"), "-Wno-int-conversion"]


def hostwidth_objects():
    out = OUT / "hostwidth"
    return out, compile_device(out, HOSTWIDTH, {"common": ["-Dsound_now=__real_sound_now"]}, linux_outputs=True)


def device():
    """The sound test's parts on the device, built TEST-ONLY with host-width game pointers."""
    out, objects = hostwidth_objects()
    # Give the test clock the name sound_now. hostwidth_objects renames the device clock to __real_sound_now.
    # The free and dlopen wrappers stay unused.
    observe = out / "observe_test.o"
    run(HOST + HOSTWIDTH + ["-D__wrap_sound_now=sound_now", "-D__real_free=free", "-D__real_dlopen=dlopen",
                            "-D__wrap_free=port_unused_free", "-D__wrap_dlopen=port_unused_dlopen",
                            "-Wno-incompatible-library-redeclaration", "-c", SOUND / "observe_test.c", "-o", observe])
    decoder = out / "stand_in_music.dylib"
    run(STAND_IN + ["-o", decoder, SOUND / "music_test_linux.c"])
    env = {name: value for name, value in os.environ.items() if not name.startswith(("HALO2_PORT_SOUND", "SOUND_"))}
    env["HALO2_PORT_SOUND_MUSIC_LIBRARY"] = str(decoder)
    with open(out / "test.log", "w") as log:
        bench = MacBench(HOST + HOSTWIDTH, None, [*objects, observe], env, log)
        for check in part_checks([(name, part, "") for name, part in DEVICE_PARTS], bench, None):
            print(f"device {check.title}: {'FAIL' if check.failed else 'PASS'} ({len(check.passed)} passed)")
            for line in check.failed[:8]:
                print("    ", line[:700])


# Compare individual samples across both channels of the two-second tone.
MIN_SAMPLES = 160_000
MAX_SAMPLE_ERROR = 1
MIN_PEAK = 1000


def music():
    """Homebrew FFmpeg through music_linux.c: the record layouts, then a WMAv2 tone made here and decoded."""
    out = OUT / "music"
    out.mkdir(parents=True, exist_ok=True)
    layout = out / "layout.c"
    layout.write_text(r'''#include <stddef.h>
#include <libavcodec/avcodec.h>
#include "music_linux.c"
#define SAME(a, x, b, y) _Static_assert(offsetof(a, x) == offsetof(b, y), #b "." #y)
SAME(struct av_codec, id, AVCodec, id);
SAME(struct av_codec, type, AVCodec, type);
SAME(struct av_parameters, id, AVCodecParameters, codec_id);
SAME(struct av_parameters, tag, AVCodecParameters, codec_tag);
SAME(struct av_parameters, extradata, AVCodecParameters, extradata);
SAME(struct av_parameters, extradata_size, AVCodecParameters, extradata_size);
SAME(struct av_packet, data, AVPacket, data);
SAME(struct av_packet, size, AVPacket, size);
SAME(struct av_frame, extended_data, AVFrame, extended_data);
SAME(struct av_frame, nb_samples, AVFrame, nb_samples);
SAME(struct av_frame, format, AVFrame, format);
_Static_assert(format_s16 == AV_SAMPLE_FMT_S16 && format_float == AV_SAMPLE_FMT_FLT &&
               format_s16_planar == AV_SAMPLE_FMT_S16P && format_float_planar == AV_SAMPLE_FMT_FLTP, "formats");
''')
    run(HOST + ["-Wno-unused-function", "-Wno-pedantic", "-I" + str(FFMPEG / "include"), "-fsyntax-only", layout])
    print("music: music_linux.c's records match the installed FFmpeg headers (offsetof)")
    wma = out / "tone.wma"
    ffmpeg = [FFMPEG / "bin" / "ffmpeg", "-v", "error", "-y"]
    run(ffmpeg + ["-f", "lavfi", "-i", "sine=frequency=440:sample_rate=44100:duration=2", "-ac", "2",
                  "-c:a", "wmav2", "-b:a", "128k", wma])
    # As music_linux.c: ask the decoder for every frame, and leave the first one out below.
    run(ffmpeg + ["-flags2", "+skip_manual", "-i", wma, "-f", "s16le", "-c:a", "pcm_s16le", out / "reference.pcm"])
    run(ffmpeg + ["-i", wma, "-map", "0", "-c", "copy", "-f", "data", out / "blocks.bin"])

    # Compare both paths with FFmpeg's PCM. Decoding extracted blocks needs no stored game pointer.
    # Reading the whole WMA file exercises the container reader with host-width pointers.
    lead_in_bytes = 2048 * 2 * 2        # one frame of stereo pairs with 16 bits each
    reference = (out / "reference.pcm").read_bytes()[lead_in_bytes:]
    for title, extra, mode in (("shipping build, decoder only", [], "blocks"),
                               ("TEST-ONLY host-width build, container and decoder", HOSTWIDTH, "file")):
        folder = out / mode
        folder.mkdir(exist_ok=True)
        sources = (SOUND / "music.c", SOUND / "music_linux.c", HERE / "music_probe.c")
        objects = [compile_source(source, folder / (source.stem + ".o"), extra) for source in sources]
        run(BASE + ["-o", folder / "probe"] + objects)
        silent_program(folder / "probe")
        env = {k: v for k, v in os.environ.items() if k != "HALO2_PORT_SOUND_MUSIC_LIBRARY"}
        source = wma if mode == "file" else out / "blocks.bin"
        pcm = folder / "out.pcm"
        p = subprocess.run([folder / "probe", mode, source, pcm] + ([wma] if mode == "blocks" else []), env=env,
                           capture_output=True, text=True, timeout=60)
        if p.returncode:
            print(f"  FAIL {title}: exit {p.returncode} {p.stdout}{p.stderr}")
            continue
        got = pcm.read_bytes()
        count = min(len(got), len(reference)) // 2
        a, b = struct.unpack(f"<{count}h", got[:2 * count]), struct.unpack(f"<{count}h", reference[:2 * count])
        worst = max(abs(x - y) for x, y in zip(a, b))
        good = count > MIN_SAMPLES and worst <= MAX_SAMPLE_ERROR and max(a) > MIN_PEAK
        print(f"  {'PASS' if good else 'FAIL'} {title}: {len(got)} bytes (ffmpeg's: {len(reference)}), "
              f"largest difference {worst}, peak {max(a)}; {p.stdout.strip()} {p.stderr.strip()}")


def main():
    steps = {"build": build, "outputs": outputs, "coreaudio": coreaudio, "device": device, "music": music}
    OUT.mkdir(parents=True, exist_ok=True)
    for name in sys.argv[1:] or steps:
        try:
            steps[name]()
        except (RuntimeError, OSError, subprocess.TimeoutExpired) as error:
            print(f"{name}: FAILED\n{error}")
        sys.stdout.flush()


if __name__ == "__main__":
    main()
