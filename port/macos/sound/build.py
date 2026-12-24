#!/usr/bin/env python3
"""port/sound for macOS arm64, without changing it: the device as a static library, and its tests.

    python3 -B port/macos/sound/build.py [build] [outputs] [coreaudio] [device] [music]

With no names, all of them. Everything goes to build/port/macos-sound. No game image or game data.
NO TEST OPENS A REAL AUDIO DEVICE: every program is checked (silent_program) before it can run, and they
run one at a time."""
from concurrent.futures import ThreadPoolExecutor
import importlib.util
import os
from pathlib import Path
import struct
import subprocess
import sys

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOUND = ROOT / "port" / "sound"
OUT = ROOT / "build" / "port" / "macos-sound"
LLVM = Path("/opt/homebrew/opt/llvm@22/bin")
FFMPEG = Path("/opt/homebrew/opt/ffmpeg")
JOBS = 1
SDK = subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()
BASE = [str(LLVM / "clang"), "-isysroot", SDK]
HOST = BASE + ["-std=c99", "-O1", "-ffp-contract=off", "-fms-extensions", "-Wall", "-Wextra", "-Werror",
               "-Wno-unused-parameter", "-Wno-ignored-attributes", "-I" + str(ROOT / "port" / "platform"),
               "-I" + str(SOUND), "-I" + str(HERE), "-include", str(HERE / "darwin.h")]
DEVICE = ("buffer", "common", "decoder", "device", "effects", "environment", "filter", "host_output", "mixer",
          "modulation", "music", "music_linux", "output", "reverb", "routing", "samples", "stream", "voice_source")

spec = importlib.util.spec_from_file_location("sound_test", SOUND / "test.py")
T = importlib.util.module_from_spec(spec)
spec.loader.exec_module(T)


def run(command, **kwargs):
    p = subprocess.run([str(c) for c in command], capture_output=True, text=True, errors="replace",
                       timeout=kwargs.pop("timeout", 120), **kwargs)
    if p.returncode:
        raise RuntimeError("$ " + " ".join(map(str, command)) + "\n" + (p.stdout + p.stderr)[-4000:])
    return p.stdout


def silent_program(path, stand_in=None):
    """PATH, but only if it cannot reach the machine's sound: it names no audio framework and links none.
    A program with the CoreAudio output in it must name the stand-in."""
    data = Path(path).read_bytes()
    linked = run(["otool", "-L", path])
    if b"AudioToolbox.framework" in data or b"CoreAudio.framework" in data or "Audio" in linked.split(":", 1)[1]:
        raise RuntimeError(f"{path} could open a real audio device: not run")
    if (b"AudioQueueNewOutput" in data) != bool(stand_in) or (stand_in and str(stand_in).encode() not in data):
        raise RuntimeError(f"{path}: the CoreAudio output is not bound to the stand-in: not run")
    return path


class OneAtATime(T.BackgroundRun):
    """test.py's background runs, done before anything else starts."""
    def __init__(self, *arguments):
        super().__init__(*arguments)
        try:
            self.process.wait(timeout=120)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
            raise


def patched_output(folder):
    """output.c with the Apple entry it needs; the source is not touched."""
    text = (SOUND / "output.c").read_text()
    mark = '#else\n#define OUTPUT_NAMES "auto, pulse or alsa"'
    if text.count(mark) != 1:
        raise RuntimeError("output.c changed: the place for the Apple entry is gone")
    entry = '''#elif defined(__APPLE__)
#include "coreaudio.h"
#define OUTPUT_NAMES "auto or coreaudio"
static const struct output_entry outputs[] = {
    {"coreaudio", &sound_coreaudio_host, sound_coreaudio_open, sound_coreaudio_speakers,
     "sound: CoreAudio output unavailable, using silence\\n"},
};
'''
    path = folder / "output.c"
    path.write_text(text.replace(mark, entry + mark))
    return path


def compile_device(folder, extra=(), per_file=None, linux_outputs=False):
    folder.mkdir(parents=True, exist_ok=True)
    sources = {name: SOUND / (name + ".c") for name in DEVICE}
    if linux_outputs:  # the fixtures' stand-ins are ALSA and PulseAudio
        sources.update(alsa=SOUND / "alsa.c", pulse=SOUND / "pulse.c")
    else:
        sources["output"] = patched_output(folder)
        sources["coreaudio"] = HERE / "coreaudio.c"
    sources["host_faults_darwin"] = HERE / "host_faults_darwin.c"

    def one(item):
        name, source = item
        flags = list(HOST) + list(extra) + list((per_file or {}).get(name, ()))
        if name == "music_linux":
            flags += ["-include", HERE / "music_names.h"]
        if name == "coreaudio":
            flags[flags.index("-std=c99")] = "-std=gnu11"  # Apple's headers
        run(flags + ["-c", source, "-o", folder / (name + ".o")])
        return folder / (name + ".o")
    with ThreadPoolExecutor(JOBS) as pool:
        return list(pool.map(one, sources.items()))


def build():
    objects = compile_device(OUT / "obj")
    library = OUT / "libport_sound.a"
    library.unlink(missing_ok=True)
    run([LLVM / "llvm-ar", "rcs", library] + objects)
    # everything resolves: force every member into an image of its own
    run(BASE + ["-dynamiclib", "-Wl,-force_load," + str(library), "-o", OUT / "libport_sound_check.dylib"])
    names = run([LLVM / "llvm-nm", "--defined-only", "--extern-only", "--format=posix", library])
    entries = sorted({line.split()[0] for line in names.splitlines()
                      if line.startswith(("_IDirectSound", "_DirectSound", "_XAudio", "_WmaCreate"))})
    print(f"build: {len(objects)} objects, {library.relative_to(ROOT)}, links with nothing missing; "
          f"{len(entries)} game entry points, e.g. {entries[0]}")


def outputs():
    """The queue (host_output.c) with the Linux outputs and their stand-ins, and follow_test.c's own clock."""
    out = OUT / "queue"
    out.mkdir(parents=True, exist_ok=True)
    objects = {}
    for source in ([SOUND / n for n in ("output.c", "host_output.c", "pulse.c", "alsa.c", "outputs_test.c",
                                        "follow_test.c")] + [HERE / "host_faults_darwin.c"]):
        objects[source.stem] = out / (source.stem + ".o")
        run(HOST + ["-c", source, "-o", objects[source.stem]])
    driver, follow = out / "outputs_test", out / "follow_test"
    run(BASE + ["-o", driver] + [o for n, o in objects.items() if n != "follow_test"])
    run(BASE + ["-o", follow, objects["follow_test"], objects["host_faults_darwin"]])
    silent_program(driver)
    silent_program(follow)
    clean = {k: v for k, v in os.environ.items() if not k.startswith(("HALO2_PORT_SOUND", "SOUND_STAND"))}
    failed = 0
    for kind in ("alsa", "pulse"):
        library = out / f"stand_in_{kind}.dylib"
        run(BASE + ["-std=gnu99", "-O1", "-dynamiclib", f"-DSTAND_IN_{kind.upper()}", "-o", library,
                    SOUND / "outputs_test_library.c"])
        for label, arguments in (("burst 9600", ["burst", "9600"]), ("gap", ["gap"])):
            record = out / "record.pcm"
            record.unlink(missing_ok=True)
            env = dict(clean, HALO2_PORT_SOUND_OUTPUT=kind, SOUND_STAND_IN_RECORD=str(record))
            env[f"HALO2_PORT_SOUND_{kind.upper()}_LIBRARY"] = str(library)
            p = subprocess.run([driver, *arguments], env=env, capture_output=True, text=True, timeout=30)
            data = record.read_bytes() if record.exists() else b""
            samples = struct.unpack(f"<{len(data) // 2}h", data)
            got = [(samples[i] & 0x7fff) | (samples[i + 1] << 15) for i in range(0, len(samples), 2)]
            good = not p.returncode and got == list(range(9600))
            failed += not good
            print(f"  {'PASS' if good else 'FAIL'} {kind} stand-in, {label}: {len(got)} of 9600 frames in order")
    # judged by test.py's own follow_check; the last case changes to a device 200 ms further away for a while
    for case in T.FOLLOW_CASES:
        arguments = [str(x) for x in case[:3]] + ([case[3]] if case[3] else [])
        p = subprocess.run([follow, *arguments], env=clean, capture_output=True, text=True, timeout=240)
        label, problems = T.follow_check(*case, p.stdout)
        problems = [f"exit {p.returncode}"] if p.returncode else problems
        failed += bool(problems)
        print(f"  {'FAIL' if problems else 'PASS'} follow_test: {label}" + (f": {problems}" if problems else ""))
    print(f"outputs: {failed} failed")


def coreaudio():
    """The CoreAudio output against a stand-in (order, stall, loss). Never the real device."""
    out = OUT / "coreaudio"
    out.mkdir(parents=True, exist_ok=True)
    stand_in = out / "stand_in.dylib"
    run(BASE + ["-std=gnu11", "-O1", "-Wall", "-dynamiclib", HERE / "coreaudio_stand_in.c", "-o", stand_in,
                "-framework", "CoreFoundation"])
    objects = []
    patched = patched_output(out)
    for source in (patched, SOUND / "host_output.c", SOUND / "outputs_test.c", HERE / "coreaudio.c",
                   HERE / "host_faults_darwin.c"):
        flags = list(HOST)
        if source.name == "coreaudio.c":
            flags[flags.index("-std=c99")] = "-std=gnu11"
            flags.append(f'-DPORT_COREAUDIO_STAND_IN="{stand_in}"')
        objects.append(out / (source.stem + ".o"))
        run(flags + ["-c", source, "-o", objects[-1]])
    program = out / "outputs_test"
    run(BASE + ["-o", program] + objects)
    silent_program(program, stand_in)
    clean = {k: v for k, v in os.environ.items() if not k.startswith(("HALO2_PORT_SOUND", "CA_STAND"))}
    base = dict(clean, HALO2_PORT_SOUND_OUTPUT="coreaudio", HALO2_PORT_SOUND_COREAUDIO_LIBRARY=str(stand_in))
    failed = []

    def attempt(label, args, expect, **env):
        record = out / "record.pcm"
        record.unlink(missing_ok=True)
        p = subprocess.run([program, *args], env=dict(base, CA_STAND_IN_RECORD=str(record), **env),
                           capture_output=True, text=True, timeout=60)
        data = record.read_bytes() if record.exists() else b""
        samples = struct.unpack(f"<{len(data) // 2}h", data)
        problem = expect(p, samples)
        print(f"  {'FAIL' if problem else 'PASS'} {label}" + (f": {problem}\n{p.stdout}{p.stderr}" if problem else ""))
        for line in p.stderr.splitlines():
            print("        |", line)
        failed.extend([label] if problem else [])

    def numbers(samples):
        return [(samples[i] & 0x7fff) | (samples[i + 1] << 15) for i in range(0, len(samples), 2)]

    def whole(total):
        def check(p, samples):
            got = numbers(samples)
            if p.returncode or "DONE" not in p.stdout:
                return f"exit {p.returncode}"
            if got != list(range(total)):
                return f"{len(got)} frames of {total}, or out of order"
        return check

    print("coreaudio, stand-in:")
    attempt("9,600 frames at once, each once and in order (stereo)", ["burst", "9600"], whole(9600))
    attempt("a 300 ms pause of the mixer: nothing lost", ["gap"], whole(9600))

    def six(p, samples):
        if p.returncode or len(samples) != 6 * 9600:
            return f"exit {p.returncode}, {len(samples)} samples"
        for i in (0, 1, 101, 9599):
            want = (i % 7000 if i % 100 else 20000, -(i % 5000), 3 * i % 4000, 12345)
            if samples[6 * i:6 * i + 4] != want:
                return f"frame {i}: {samples[6 * i:6 * i + 6]}"
    attempt("six channels, in order, layout tag asked for", ["six", "9600"], six, HALO2_PORT_SOUND_CHANNELS="6",
            CA_STAND_IN_NEED_LAYOUT="1")

    def asked_six(p, samples):
        if "using 6 channels" not in p.stderr or len(samples) != 6 * 9600:
            return f"{len(samples)} samples"
    attempt("a 5.1 default device is asked and gets six", ["six", "9600"], asked_six, CA_STAND_IN_SPEAKERS="6",
            HALO2_PORT_SOUND_CHANNELS="auto")

    def resumed(p, samples):
        got = numbers(samples)
        if p.returncode or "DONE" not in p.stdout:
            return f"exit {p.returncode}"
        if "no sound device now" not in p.stderr or "a sound device opened" not in p.stderr:
            return "the loss or the return was not said"
        if not got or got != sorted(set(got)) or got[-1] != 288000 - 1:
            return f"{len(got)} frames, last {got[-1:]}"
    attempt("the device stops answering after 0.5 s: reopened, plays on", ["steps", "open", "write:6000", "close"],
            resumed, CA_STAND_IN_DIE_AFTER="50")

    def no_device(p, samples):
        if p.returncode or "DONE" not in p.stdout or "a sound device opened" not in p.stderr or not samples:
            return f"exit {p.returncode}, {len(samples)} samples"
    attempt("no device at the start, one a second later", ["steps", "open", "write:3000", "close"], no_device,
            CA_STAND_IN_ABSENT="2")

    def silent(p, samples):
        if p.returncode or "unavailable, using silence" not in p.stderr:
            return f"exit {p.returncode}"
    attempt("no library: said once, silence", ["burst", "480"], silent,
            HALO2_PORT_SOUND_COREAUDIO_LIBRARY=str(out / "none.dylib"))

    print(f"coreaudio: {len(failed)} failed")


HOSTWIDTH = ["-DPORT_GAME_ADDRESS_H", "-include", str(HERE / "hostwidth.h"), "-Wno-int-conversion"]


def hostwidth_objects():
    out = OUT / "hostwidth"
    return out, compile_device(out, HOSTWIDTH, {"common": ["-Dsound_now=__real_sound_now"]}, linux_outputs=True)


def device():
    """test.py's C fixtures on the device, built TEST-ONLY with host-width game pointers."""
    out, objects = hostwidth_objects()
    T.OUT = out
    T.LINK = BASE
    T.STAND_IN_CC = BASE + ["-std=gnu99", "-O1", "-dynamiclib"]
    real_run = T.run
    host = HOST + HOSTWIDTH

    def compile_one(command, source, prefix, log):
        obj = out / (prefix + source.stem + ".o")
        extra = []
        if source.name == "observe_test.c":  # GNU ld's --wrap, by name
            extra = ["-D__wrap_sound_now=sound_now", "-D__real_free=free", "-D__real_dlopen=dlopen",
                     "-D__wrap_free=port_unused_free", "-D__wrap_dlopen=port_unused_dlopen",
                     "-Wno-incompatible-library-redeclaration"]
        real_run(command + extra + ["-c", source, "-o", obj], log)
        return obj

    T.compile_one = compile_one
    T.BackgroundRun = OneAtATime
    T.ThreadPoolExecutor = lambda workers: ThreadPoolExecutor(1)
    T.link_objects = lambda objs, nm, log: {o: o for o in objs}
    def checked_run(cmd, log, **kw):
        cmd = [c for c in cmd if not str(c).startswith("-Wl,--wrap")]
        if [str(c) for c in cmd[1:]] == ["rooms"]:
            return ""  # clock_test has that mode on Linux only: its checks then fail, the play runs are judged
        result = real_run(cmd, log, **kw)
        if "-o" in cmd and "-c" not in cmd and "-dynamiclib" not in cmd:
            silent_program(cmd[cmd.index("-o") + 1])
        return result
    T.run = checked_run
    T.windows_device_program = lambda *a, **k: (None, None, "not on a Mac")
    env = dict(os.environ, HALO2_PORT_SOUND_MUSIC_LIBRARY=str(out / "stand_in_music.dylib"))
    for name in ("HALO2_PORT_SOUND_WAV", "HALO2_PORT_SOUND_OUTPUT") + T.OUTPUT_VARIABLES:
        env.pop(name, None)
    env["HALO2_PORT_SOUND_MUSIC_LIBRARY"] = str(out / "stand_in_music.dylib")
    with open(out / "test.log", "w") as log:
        real_run(T.STAND_IN_CC + ["-o", env["HALO2_PORT_SOUND_MUSIC_LIBRARY"], SOUND / "music_test_library.c"], log)
        observe = compile_one(host, SOUND / "observe_test.c", "inspect_", log)
        everything = [*objects, observe]
        identity = {o: o for o in everything}
        for name in ("clock", "order", "speaker", "positions", "room_send", "moving", "level", "loud", "echo",
                     "numbers", "voice"):
            try:
                lines, count, ok = getattr(T, name + "_checks")(host, "nm", identity, everything, env, log)
            except Exception as error:  # a check that died is a result here
                lines, count, ok = [f"{type(error).__name__}: {error}"], 0, False
            print(f"device {name}: {'PASS' if ok else 'FAIL'} ({count} passed)")
            if not ok:
                for line in [x for x in lines if "FAIL" in x or len(lines) == 1][:8]:
                    print("    ", line[:700])


def music():
    """Homebrew FFmpeg through music_linux.c: the record layouts, then a WMAv2 tone made here and decoded."""
    out = OUT / "music"
    out.mkdir(parents=True, exist_ok=True)
    layout = out / "layout.c"
    layout.write_text(r'''#include <stddef.h>
#include <libavcodec/avcodec.h>
#include "music_linux.c"
#define SAME(a, x, b, y) _Static_assert(offsetof(a, x) == offsetof(b, y), #b "." #y)
SAME(struct library_codec, id, AVCodec, id);
SAME(struct library_codec, type, AVCodec, type);
SAME(struct library_form, id, AVCodecParameters, codec_id);
SAME(struct library_form, tag, AVCodecParameters, codec_tag);
SAME(struct library_form, settings, AVCodecParameters, extradata);
SAME(struct library_form, settings_bytes, AVCodecParameters, extradata_size);
SAME(struct library_block, data, AVPacket, data);
SAME(struct library_block, size, AVPacket, size);
SAME(struct library_sound, planes, AVFrame, extended_data);
SAME(struct library_sound, samples, AVFrame, nb_samples);
SAME(struct library_sound, kind, AVFrame, format);
_Static_assert(kind_words == AV_SAMPLE_FMT_S16 && kind_floats == AV_SAMPLE_FMT_FLT &&
               kind_words_apart == AV_SAMPLE_FMT_S16P && kind_floats_apart == AV_SAMPLE_FMT_FLTP, "kinds");
''')
    run(HOST + ["-Wno-unused-function", "-Wno-pedantic", "-I" + str(FFMPEG / "include"), "-fsyntax-only", layout])
    print("music: music_linux.c's records match the installed FFmpeg headers (offsetof)")
    wma = out / "tone.wma"
    ffmpeg = [FFMPEG / "bin" / "ffmpeg", "-v", "error", "-y"]
    run(ffmpeg + ["-f", "lavfi", "-i", "sine=frequency=440:sample_rate=44100:duration=2", "-ac", "2",
                  "-c:a", "wmav2", "-b:a", "128k", wma])
    run(ffmpeg + ["-i", wma, "-f", "s16le", "-c:a", "pcm_s16le", out / "reference.pcm"])
    run(ffmpeg + ["-i", wma, "-map", "0", "-c", "copy", "-f", "data", out / "blocks.bin"])
    reference = (out / "reference.pcm").read_bytes()
    for title, extra, mode in (("shipping build, decoder only", [], "blocks"),
                               ("TEST-ONLY host-width build, container and decoder", HOSTWIDTH, "file")):
        folder = out / mode
        folder.mkdir(exist_ok=True)
        objects = []
        for source in (SOUND / "music.c", SOUND / "music_linux.c", HERE / "music_probe.c"):
            flags = HOST + extra + (["-include", HERE / "music_names.h"] if source.name == "music_linux.c" else [])
            objects.append(folder / (source.stem + ".o"))
            run(flags + ["-c", source, "-o", objects[-1]])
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
        good = count > 4 * 80000 / 2 and worst <= 1 and max(a) > 1000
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
