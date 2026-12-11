"""Build the sound device, verify the game ABI and check its calls and rendered samples."""
import argparse
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOUND = ROOT / "port" / "sound"
OUT = ROOT / "build" / "port" / "sound"
CALLERS = ("unknown_21e4b0", "unknown_21e330", "unknown_221490", "unknown_191270",
           "unknown_21fa80", "unknown_124f90", "unknown_2ae170", "sound_stream_flush")
GAME_SUPPORT = ("unknown_21e230", "unknown_21e270", "unknown_12c040", "unknown_0e4050",
                "crc", "unknown_218850", "unknown_13b390", "unknown_17ca10")
FAMILIES = ("startup", "frame", "buffer", "stream", "decoder", "effects", "game", "sources", "mixer")
# Lane 7 reads this literal for a whole-game build. The first include
# directory holds a C view only while the platform header needs one.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1", "-mstackrealign",
              "-fms-extensions", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64",
              "-Ibuild/port/sound/include", "-Iport/platform"]
GAME_CXX = ["clang++", "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10",
            "-msse", "-msse2", "-std=gnu++11", "-fms-extensions", "-fms-compatibility",
            "-fasm-blocks", "-Xclang", "-fno-wchar", "-Wno-error=address-of-temporary",
            "-Wno-c++11-narrowing", "-fno-exceptions", "-fno-rtti", "-fcheck-new", "-w",
            "-Xclang", "-fdefault-calling-conv=fastcall", "-DGAME_BUILD=1", "-O1"]
LINK = ["clang", "--target=i686-linux-gnu", "-m32", "-no-pie", "-Wl,--gc-sections"]
SECTIONS = ["-ffunction-sections", "-fdata-sections"]
RESET_COUNTER = "g_dwDirectSoundDeltaPanicCount"


def run(cmd, log, **kwargs):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace",
                       timeout=60, **kwargs)
    log.write("$ " + " ".join(map(str, cmd)) + "\n" + p.stdout + p.stderr)
    if p.returncode:
        raise RuntimeError((p.stdout + p.stderr)[-5000:] or f"{cmd[0]} exited {p.returncode}")
    return p.stdout


def compile_one(command, source, prefix, log):
    obj = OUT / "obj" / (prefix + source.stem + ".o")
    run(command + SECTIONS + ["-c", source, "-o", obj], log)
    return obj


def llvm_nm():
    for name in ["llvm-nm"] + [f"llvm-nm-{n}" for n in range(24, 13, -1)]:
        if shutil.which(name):
            return name
    raise RuntimeError("llvm-nm is required to measure the game objects")


def symbols(nm, obj, flag, log):
    lines = run([nm, flag, "--extern-only", "--format=posix", obj], log).splitlines()
    return {line.split()[0] for line in lines if line.split()}


def strip_comments(source):
    return re.sub(r"/\*.*?\*/|//[^\n]*", " ", source, flags=re.S)


def prepare_header(platform):
    """Expose the same records and declarations to C until the four object bodies are guarded."""
    original = (platform / "sound_device.h").read_text()
    directory = OUT / "include"
    directory.mkdir(parents=True, exist_ok=True)
    dest = directory / "sound_device.h"
    clean = strip_comments(original)
    probe = subprocess.run(RUNTIME_CC[:7] + ["-I" + str(platform), "-x", "c", "-fsyntax-only", "-"],
                           input="#include <sound_device.h>\n", text=True, capture_output=True)
    if probe.returncode == 0:
        dest.unlink(missing_ok=True)
        return clean
    pattern = r"(?ms)^(struct (?:XMediaObject|IDirectSound(?:Buffer|Stream)?))\s*\{.*?^\};"
    view, count = re.subn(pattern, r"\1;", clean)
    if count != 4:
        raise RuntimeError(probe.stderr)
    content = "/* C view of the selected platform sound declarations. */\n" + view
    if not dest.exists() or dest.read_text() != content:
        dest.write_text(content)
    return clean


def inventory(header, nm, callers, log):
    declared = set(re.findall(r"\bWINAPI\s+(\w+)\s*\(", header))
    virtual = set()
    for tag, kind in (("IDirectSoundStream", "stream"), ("XMediaObject", "decoder")):
        body = re.search(r"struct " + tag + r"\s*\{(.*?)\n\};", header, re.S).group(1)
        for method in re.findall(r"virtual\s+\w+\s+(\w+)\(", body):
            if not method.startswith("port_slot"):
                virtual.add(kind + "." + method)
    imports = set().union(*(symbols(nm, obj, "--undefined-only", log) for obj in callers))
    if RESET_COUNTER not in imports:
        raise RuntimeError("the frame caller no longer references the reset counter")
    direct = {}
    for symbol in imports:
        match = re.fullmatch(r"_(\w+)@\d+", symbol)
        if match and match[1] in declared:
            direct[match[1]] = symbol
    if declared != direct.keys():
        raise RuntimeError("sound declarations missing from the compiled callers: " +
                           ", ".join(sorted(declared - direct.keys())))
    # Member forms in the game compile to their named entry. Ignore comments.
    patterns = set()
    for folder in (ROOT / "src", ROOT / "include"):
        for path in folder.rglob("*"):
            if path.suffix in (".cpp", ".c", ".h", ".inl"):
                source = strip_comments(path.read_text(errors="replace"))
                patterns.update(re.findall(r"\b(\w+)\s*\(", source))
    for call in declared | virtual:
        member = call.rsplit("_", 1)[-1].rsplit(".", 1)[-1]
        if call not in patterns and member not in patterns:
            raise RuntimeError(f"no source call for {call}")
    media = strip_comments((ROOT / "src/unknown_2ae170.cpp").read_text())
    driver = strip_comments((ROOT / "src/unknown_21e330.cpp").read_text())
    receivers = {"decoder": r"\bm_decoder", "stream": r"(?:\bstream->stream|\(\*stream\))"}
    for key in virtual:
        kind, method = key.split(".")
        if not re.search(receivers[kind] + r"->" + method + r"\s*\(", media + driver):
            raise RuntimeError(f"no call through the {kind} table for {method}")
    return direct, virtual


def link_objects(objects, nm, log):
    """Give each complete Microsoft name a distinct ELF name, as the whole-game link does."""
    names = set()
    for obj in objects:
        names.update(symbols(nm, obj, "--defined-only", log))
        names.update(symbols(nm, obj, "--undefined-only", log))
    mapping = OUT / "names.map"
    mapping.write_text("".join(f"{name} {name.replace('@', '~')}\n" for name in sorted(names) if "@" in name))
    result = {}
    for obj in objects:
        dest = OUT / "link" / obj.name
        run(["objcopy", "--redefine-syms=" + str(mapping), obj, dest], log)
        result[obj] = dest
    return result


def game_support(game, name, log):
    # The ratio helper and one virtual send exist only inline in their own
    # units. Force their ordinary out-of-line copies for the real callers.
    if name in ("unknown_0e4050", "unknown_2ae170"):
        path = OUT / ("keep_" + name + ".cpp")
        body = '/* Retain the inline game helper referenced by another unit. */\n'
        if name == "unknown_2ae170":
            body += '#define __forceinline inline\n'
        body += f'#include "{name}.cpp"\n'
        if name == "unknown_0e4050":
            body += 'auto *volatile keep_ratio = &function_12aff0;\n'
        else:
            body += ('void keep_send(c_sound_effects *e, s_mixbin_settings *bins) {\n'
                     '    e->c_sound_effects::add_send(0, 0, s_decibels(0ul), bins);\n}\n')
        path.write_text(body)
        return compile_one(game + ["-fno-inline-functions", "-I" + str(ROOT / "src")], path, "game_", log)
    return compile_one(game, ROOT / "src" / (name + ".cpp"), "game_", log)


def stereo(values):
    return [(v, v) for v in values]


def mix_reference():
    """Independent frame sequences for the short voices and their control changes."""
    expected = {}
    signals = {"mono8": stereo([-32768, 32512, 0]),
               "stereo8": [(-32768, 32512), (0, -256), (-32512, 32256)],
               "mono16": stereo([-256, 32640, -511]),
               "stereo16": [(-256, 32640), (-511, -32757), (32767, 0)]}
    for channels in (1, 2):
        values = [start + i for start in (1000, 200) for i in range(64)]
        signals[f"block{channels}"] = [(v, v if channels == 1 else -v) for v in values]
    for name, values in signals.items():
        for voice in ("buffer", "stream"):
            expected[name + "_" + voice] = values

    expected.update(loop=stereo([0, 500, 1000, 2000, 3000, 1500, 0]),
                    pause=stereo([0] * 3), resume=stereo([500, 1000, 2000]),
                    stopped=stereo([0, 0]), one_shot=stereo([1000, 2000, 3000, 3000, 0, 0]),
                    rate44100=stereo([round(min(i * 147 / 160, 146) * 128) for i in range(160)]))
    for name, level, count in (("tone", -600, 8), ("quiet", -6399, 2)):
        peak = 20000 * 10 ** (level / 2000) / 2
        expected[name] = [(round(sign * peak), round(sign * peak / 4)) for sign in [1, -1] * (count // 2)]
    surround = round(10000 / math.sqrt(2))
    for name, value in (("left", (10000, 0)), ("right", (0, 10000)), ("centre", (surround, surround)),
                        ("lfe", (5000, 5000)), ("rear_l", (surround, 0)), ("rear_r", (0, surround)),
                        ("alt_l", (10000, 0)), ("alt_r", (0, 10000)), ("alt_rear_l", (surround, 0)),
                        ("alt_rear_r", (0, surround)), ("bass_send", (5000, 5000)),
                        ("impulse_send", (5000, 5000)), ("wet_only", (0, 0))):
        expected[name] = [value]
    for name in ("floor", "mute", "return_stop", "empty_routes", "release"):
        expected[name] = stereo([0, 0])
    expected["return"] = [(501, 0)] * 2
    expected.update(short_refills=stereo([1000, 4000, -500, -1500]), starved=stereo([0, 0]),
                    after_starvation=stereo([2000, 6000]), flush_deadline=stereo([200] * 512 + [0] * 4))
    for name, value in (("coincident", (surround, surround)), ("staged_position", (surround, surround)),
                        ("right_distance", (0, 2500)), ("staged_axes", (0, 2500)),
                        ("rotated_axes", (1768, 1768)), ("far_clamp", (0, 0)),
                        ("source_rolloff", (1667, 0)),
                        ("diagonal", (round(10000 * math.sqrt(.2)), round(10000 * math.sqrt(.8)))),
                        ("voice_input", (1000, 0)), ("voice_send_and_dry", (100, 1000)),
                        ("voice_input_paused", (0, 1000)), ("voice_input_cleared", (0, 1000))):
        expected[name] = [value] * 2
    expected.update(ordered=[(3000, 400)] * 2, ordered_levels=[(300, 400)] * 2,
                    packet_start=stereo([0, 1000, 2000]), packet_edge=stereo([4000]),
                    pitch_and_refill=stereo([6000, 8000, -4000, -2000, 1000, 0]),
                    sum=stereo([32767, -32768, 30000, -30000]))
    return expected


def wave_samples(path):
    data = path.read_bytes()
    header = (b"RIFF", len(data) - 8, b"WAVE", b"fmt ", 16, 1, 2, 48000, 192000, 4, 16,
              b"data", len(data) - 44)
    if len(data) < 44 or len(data) % 4 or struct.unpack_from("<4sI4s4sIHHIIHH4sI", data) != header:
        raise RuntimeError(f"invalid stereo wave header or sizes in {path.name}")
    return list(struct.iter_unpack("<hh", data[44:]))


def capture(program, args, directory, env, log):
    result = subprocess.run([OUT / program, *args], cwd=directory, env=env, capture_output=True,
                            text=True, timeout=15)
    log.write(result.stdout + result.stderr)
    if result.returncode or "DONE" not in result.stdout.splitlines():
        raise RuntimeError(f"{program} capture failed: " + (result.stderr or result.stdout)[-2000:])
    return result


def check_impulse(samples, markers):
    start, stop = map(int, markers)
    if not 0 <= start <= stop <= len(samples) or stop - start < 48000:
        raise RuntimeError("game capture lacks a full second of the impulse")
    # The 255-to-0 wrap spans 48 output frames. Its final step is unique in the ramp.
    cycle = next((i for i in range(start + 1, stop) if samples[i] == (-16384, -16384) and
                  samples[i - 1][0] == round(-16384 + 255 * 128 / 48)), None)
    if cycle is None:
        raise RuntimeError("game impulse wrap or gain differs")
    def f32(x):
        return struct.unpack("<f", struct.pack("<f", x))[0]
    curve = [round(f32(f32(i * f32(0.001)) * 255)) for i in range(1000)]
    for i in range(start, stop):
        index, sub = divmod((i - cycle) % 48000, 48)
        sample = round(128 * (curve[index] - 128 + (curve[(index + 1) % 1000] - curve[index]) * sub / 48))
        if samples[i] != (sample, sample):
            raise RuntimeError(f"game impulse frame {i - start}: got {samples[i]}, expected {(sample, sample)}")
    return stop - start


def output_checks(env, log):
    expected = mix_reference()
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        directory = Path(tmp)
        default = capture("mixer_test", [], directory, env, log)
        if list(directory.iterdir()) or default.stderr or "OUTPUT 0 0" not in default.stdout.splitlines():
            raise RuntimeError("default output produced a file or diagnostic")
        wave = directory / "mix.wav"
        recording = dict(env, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_OUTPUT="pulse")
        result = capture("mixer_test", [], directory, recording, log)
        if "OUTPUT 0 1" not in result.stdout.splitlines():
            raise RuntimeError("wave selection also opened a host output")
        samples = wave_samples(wave)
        spans = re.findall(r"^SPAN (\w+) (\d+) (\d+)$", result.stdout, re.M)
        if len(spans) != len(expected) or {s[0] for s in spans} != expected.keys():
            raise RuntimeError("mixer spans differ from the sample reference")
        end = 0
        for name, start, count in spans:
            start, count = int(start), int(count)
            values = expected[name]
            if start != end or len(values) != count or start + count > len(samples):
                raise RuntimeError(f"{name}: invalid output extent")
            for i, value in enumerate(values):
                if samples[start + i] != value:
                    raise RuntimeError(f"{name} frame {i}: got {samples[start + i]}, expected {value}")
            end += count
        if end != len(samples):
            raise RuntimeError("extra frames at wave close")
        wave.replace(OUT / "mix-check.wav")
        result = capture("game_test", ["capture"], directory, recording, log)
        samples = wave_samples(wave)
        markers = re.search(r"^IMPULSE (\d+) (\d+)$", result.stdout, re.M)
        if not markers:
            raise RuntimeError("missing game impulse interval")
        matched = check_impulse(samples, markers.groups())
        wave.replace(OUT / "game-impulse.wav")
        pulse_env = dict(env, HALO2_PORT_SOUND_OUTPUT="pulse", PULSE_COOKIE=str(directory / "cookie"),
                         XDG_CONFIG_HOME=str(directory / "config"))
        config = directory / "client.conf"
        config.write_text("# Disable server startup during the connection check.\nautospawn = no\n")
        pulse_env["PULSE_CLIENTCONFIG"] = str(config)
        fallback = capture("mixer_test", ["host"], directory, dict(pulse_env, SOUND_TEST_HIDE_PULSE="1"), log)
        notice = "sound: PulseAudio unavailable, using silence"
        if fallback.stderr.splitlines() != [notice] or "HOST 1 0" not in fallback.stdout.splitlines():
            raise RuntimeError("missing host library did not fall back to silence with one message")
        host = capture("mixer_test", ["host"], directory, pulse_env, log)
        if "HOST 1 1" in host.stdout.splitlines() and not host.stderr:
            pulse_result = "connected"
        elif "HOST 1 0" in host.stdout.splitlines() and host.stderr.splitlines() == [notice]:
            pulse_result = "unavailable, silent fallback"
        else:
            raise RuntimeError("host open/close check failed: " + host.stderr)
    return [f"mix: {len(expected)} of {len(expected)} stereo spans match ({end} frames)",
            f"output: 5 of 5 passed (default silence, wave selection, two headers, {matched} game impulse frames)",
            f"host: 2 of 2 passed (missing-library fallback and installed-library open/close: {pulse_result})"]


def measure(args, log):
    header = prepare_header(args.platform)
    host = RUNTIME_CC[:-2] + ["-I" + str(OUT / "include"), "-I" + str(args.platform),
                              "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter"]
    game = GAME_CXX + ["-include", args.compat / "msvc.h", "-I" + str(args.compat),
                       "-I" + str(args.platform), "-I" + str(ROOT / "include")]
    nm = llvm_nm()
    callers = {s: compile_one(game, ROOT / "src" / (s + ".cpp"), "game_", log) for s in CALLERS}
    direct, virtual = inventory(header, nm, callers.values(), log)
    expected = set(direct) | virtual
    census = f"{len(direct)} named calls from {len(callers)} game objects and {len(virtual)} virtual methods"
    if args.baseline:
        return [census, f"Start: 0 of {len(expected)} sound calls checked"], True

    native = [compile_one(host, p, "sound_", log) for p in sorted(SOUND.glob("*.c"))
              if "_test" not in p.stem]
    defined = set().union(*(symbols(nm, obj, "--defined-only", log) for obj in native))
    exports = {n for n in defined if re.fullmatch(r"[_@]\w+@\d+", n)}
    unexpected = {n for n in defined - exports - {RESET_COUNTER} if not n.startswith("sound_")}
    if unexpected:
        raise RuntimeError("unexpected device exports: " + ", ".join(sorted(unexpected)))
    if exports != set(direct.values()) or RESET_COUNTER not in defined:
        raise RuntimeError("game and device symbols differ: " + ", ".join(sorted(exports ^ set(direct.values()))) +
                           ("; missing reset counter" if RESET_COUNTER not in defined else ""))

    families = FAMILIES[:FAMILIES.index(args.through) + 1]
    runtime = [compile_one(host, p, "runtime_", log) for p in sorted(args.runtime.glob("*.c"))
               if "_test" not in p.stem]
    if not runtime:
        raise RuntimeError("no runtime sources in " + str(args.runtime))
    runtime.append(compile_one(host, args.compat / "msvc_runtime.c", "compat_", log))
    observe = compile_one(host, SOUND / "observe_test.c", "inspect_", log)
    tests = {f: compile_one(game, SOUND / (f + "_test.cpp"), "test_", log) for f in families}
    support = []
    if "game" in families:
        support = [callers[n] for n in ("unknown_21e4b0", "unknown_21e330", "unknown_221490",
                                        "unknown_191270", "sound_stream_flush")]
        support.extend(game_support(game, name, log) for name in (*GAME_SUPPORT, "unknown_2ae170"))
    objects = link_objects([*native, *runtime, observe, *tests.values(), *support], nm, log)
    report = [census, f"ABI: {len(exports)} named calls and the per-frame counter match the game objects"]
    passed, failed = set(), set()
    ok = True
    env = dict(os.environ, HALO2_PORT_ROOT=str(OUT / "host"), HALO2_PORT_GAMEPADS="0")
    for key in ("HALO2_PORT_SOUND_WAV", "HALO2_PORT_SOUND_OUTPUT", "SOUND_TEST_HIDE_PULSE"):
        env.pop(key, None)
    for family, test in tests.items():
        binary = OUT / (family + "_test")
        inputs = [test, observe, *native, *runtime] + (support if family == "game" else [])
        wrap = ["-Wl,--wrap=?function_1915f0~~YIXXZ"] if family == "game" else []
        run(LINK + wrap + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", binary] +
            [objects[obj] for obj in inputs] + ["-lpthread", "-lm", "-ldl"], log)
        p = subprocess.run([binary], cwd=OUT, env=env, capture_output=True, text=True, timeout=15)
        log.write(p.stdout + p.stderr)
        group, group_failed = set(), set()
        done = False
        for line in p.stdout.splitlines():
            if line == "DONE":
                done = True
                continue
            fields = line.split(" ", 2)
            if len(fields) == 3 and fields[0] in ("PASS", "FAIL"):
                label = fields[1]
                if fields[0] == "FAIL":
                    failed.add(label)
                    group_failed.add(label)
                    report.append(line)
                elif label in expected:
                    group.add(label)
                elif not label.startswith("test."):
                    raise RuntimeError("unrecognized check: " + line)
        if not done or (p.returncode and not (p.returncode == 1 and group_failed)):
            ok = False
            report.append(f"{family}: stopped with exit {p.returncode}; see test.log")
        else:
            passed.update(group)
        report.append(f"{family}: {len(group - failed)} distinct calls passing, "
                      f"{p.stdout.count('PASS ')} checks passed")
    passed -= failed
    missing = sorted(expected - passed)
    if "mixer" in tests and ok and not failed:
        report.extend(output_checks(env, log))
    report.append(f"End: {len(passed)} of {len(expected)} sound calls implemented and passing")
    if missing:
        report.append("without passing checks: " + ", ".join(missing))
    return report, ok and not failed and ("game" not in tests or not missing)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for folder in ("platform", "compat", "runtime"):
        parser.add_argument("--" + folder, type=Path, default=SOUND.parent / folder)
    parser.add_argument("--through", choices=FAMILIES, default=FAMILIES[-1])
    parser.add_argument("--baseline", action="store_true", help="count calls using only the game objects")
    parser.add_argument("--prepare", action="store_true", help="prepare the current platform header for a C build")
    args = parser.parse_args()
    for folder in ("platform", "compat", "runtime"):
        setattr(args, folder, getattr(args, folder).resolve())
    if args.prepare:
        prepare_header(args.platform)
        return 0
    for folder in ("obj", "link", "host"):
        (OUT / folder).mkdir(parents=True, exist_ok=True)
    with (OUT / "test.log").open("w") as log:
        try:
            report, ok = measure(args, log)
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
            report, ok = [str(error)], False
    summary = "\n".join(report) + "\n"
    (OUT / "summary.txt").write_text(summary)
    print(summary, end="")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
