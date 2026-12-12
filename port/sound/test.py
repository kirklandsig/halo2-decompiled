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
FAMILIES = ("startup", "frame", "buffer", "stream", "decoder", "effects", "game", "sources", "mixer", "processing")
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


def filter_reference(signal, hz, db, peak=False, quality=2, shifts=None):
    """Recover the caller's quantized parameters and evaluate the direct difference equation."""
    if 30 <= hz <= 8000:
        word = int(math.log(2 * math.sin(math.pi * hz / 48000)) * 5909.2788)
        hz = 48000 / math.pi * math.asin(math.exp(word / 5909.2788) / 2)
    hz = max(30, min(8000, hz))
    if peak:
        delta = int(math.expm1(db * .115129255) * 8192)
        a = math.sqrt(1 + max(-8191, min(32767, delta)) / 8192)
        q = 1 + quality
    else:
        word = min(65535, int(math.exp(-min(22.5, db) * .115129255) * 32768))
        a = 1
        q = min(10 ** (22.5 / 20), 32768 / max(1, word))
    x1 = x2 = y1 = y2 = 0
    out = []
    for i, x in enumerate(signal):
        frequency = hz if shifts is None else max(30, min(8000, hz * 2 ** shifts[i]))
        w = 2 * math.pi * frequency / 48000
        cosw = math.cos(w)
        alpha = math.sin(w) / (2 * q)
        if peak:
            numerator = (1 + alpha * a) * x - 2 * cosw * x1 + (1 - alpha * a) * x2
        else:
            numerator = (1 - cosw) * (x + 2 * x1 + x2) / 2
        y = (numerator + 2 * cosw * y1 - (1 - alpha / a) * y2) / (1 + alpha / a)
        out.append(y)
        x2, x1, y2, y1 = x1, x, y1, y
    return out


def filter_cases():
    left = [12000] + [0] * 95
    right = [0] * 4 + [-8000] + [0] * 91
    def filtered(left_samples, right_samples):
        return list(zip(map(round, left_samples), map(round, right_samples)))

    low = filter_reference(left, 1200, 0)
    peak = filter_reference(left, 1200, 7.5, True)
    shared = filter_reference([9000] + [0] * 95, 1200, 0)
    ring = stereo(map(round, filter_reference([12000] + [0] * 126, 1200, 0)))
    return {
        "bypass": list(zip(left, right)), "lowpass": filtered(low, filter_reference(right, 6000, 3.5)),
        "equalizer": filtered(peak, filter_reference(right, 6000, -7.5, True)),
        "combined": stereo(map(round, filter_reference(low, 6000, -7.5, True))),
        "filter_limits": filtered(filter_reference(left, 10, 36), filter_reference(right, 10000, 3.5)),
        "buffer_filter": stereo(map(round, low[:17])), "switch_bypass": stereo([0] * 11),
        "shared_filter": stereo(map(round, shared[:1])), "shared_filter_tail": stereo(map(round, shared[1:])),
        "buffer_ring": ring, "stream_ring": ring,
    }


def tone(i):
    phase = i % 64
    return (phase - 16 if phase < 32 else 48 - phase) * 512


def modulation_cases():
    def lfo(age, delay):
        return math.sin(2 * math.pi * max(0, age // 32 - delay) / 128)

    phase = 0
    unit = 48000 * 4096
    pitched = []
    for i in range(4224):
        frame, frac = divmod(phase, unit)
        pitched.append(tone(frame) + (tone(frame + 1) - tone(frame)) * frac / unit)
        ratio = 2 ** (.5 * lfo(i, 3)) if i < 4160 else 1
        phase += int(unit * ratio + .5)
    shifts = [1.5 * lfo(i, 0) for i in range(4096)]
    modulated = filter_reference(pitched[:4096], 1200, 0, shifts=shifts)
    swept = filter_reference([tone(i) for i in range(2048)], 1200, 0, shifts=shifts)
    equalized = filter_reference(swept, 6000, -7.5, True)
    attack = [12000 * i / 512 for i in range(512)]
    release = [(512 - i) / 512 for i in range(512)]
    spans = {
        "pitch_on": pitched[:2109], "osc_pause": [0] * 47, "pitch_resume": pitched[2109:4160],
        "pitch_reset": pitched[4160:],
        "combined_oscillators": [v * 10 ** (-3 * lfo(i, 0) / 20) for i, v in enumerate(modulated)],
        "moving_lowpass_fixed_peak": [v * 10 ** (-3 * lfo(i, 0) / 20) for i, v in enumerate(equalized)],
        "attack": attack, "sustain": [12000] * 53, "release_gain": [12000 * x for x in release] + [0] * 3,
        "new_attack": attack[:197], "release_during_attack": [attack[197] * x for x in release] + [0] * 2,
    }
    return {name: stereo(map(round, values)) for name, values in spans.items()}


def shelf(signal, bass, treble):
    split = math.tan(math.pi * 5000 / 48000)
    previous = low = 0
    for x in signal:
        low = (split * (x + previous) + (1 - split) * low) / (1 + split)
        previous = x
        yield low * bass + (x - low) * treble


def environment_cases():
    signals = {}
    # DC plus a tone at Nyquist. Keep the crossover history through the
    # committed setting changes, then weight the bands independently.
    alternating = [12000, 0] * 136
    bands = iter(zip(alternating, shelf(alternating, 1, 0)))
    for name, count, base, low_db, high_db in (
        ("open_direct", 64, 1, 0, 0), ("obstructed_direct", 97, 10 ** (-600 / 2000), 0, -2000),
        ("occluded_direct", 95, 10 ** (-600 / 2000), -600, -4700), ("muted_direct", 16, 0, -600, -4700),
    ):
        values = []
        for _ in range(count):
            x, low = next(bands)
            values.append(round(base * (low * 10 ** (low_db / 2000) + (x - low) * 10 ** (high_db / 2000))))
        signals[name] = stereo(values)
    wet = shelf(([12000, 0] * 64)[:127], 10 ** (-1100 / 2000), 10 ** (-2800 / 2000))
    signals["occluded_wet"] = stereo(map(round, shelf(wet, 1, 10 ** (-600 / 2000))))
    source = filter_reference([12000] + [0] * 191, 2400, 6)
    direct = shelf(source, 10 ** ((-602 - 602 / 4) / 2000), 10 ** ((-602 - 249 - 1204 - 602) / 2000))
    room = shelf(source, 10 ** ((-1804 - 602 / 4) / 2000), 10 ** ((-1804 - 1804 - 602) / 2000))
    signals["game_environment"] = [(round((1.5 * d + r) / math.sqrt(2)), round((.5 * d + r) / math.sqrt(2)))
                                   for d, r in zip(direct, room)]
    return signals


def room_cases():
    impulse = [0] * 96
    impulse[48] = 12000
    signals = {"early_wet": stereo(impulse)}
    # With equal decay in both bands and zero diffusion each comb has a
    # geometric impulse train. Sum those trains without running delay lines.
    sides = []
    for lengths in ((1429, 1723, 1877, 2137), (1493, 1747, 1933, 2203)):
        channel = [0.] * 24576
        for delay in lengths:
            for i in range(96, len(channel), delay):
                channel[i] += 3000 * .001 ** ((i - 96) / (48000 * .2))
        sides.append(map(round, channel))
    signals["comb_tail"] = list(zip(*sides))
    signals["diffuse_tail"] = None
    signals["before_reload"] = None
    for name, count in (("room_floor", 5000), ("cleared_tail", 2300), ("reloaded_tail", 2300)):
        signals[name] = stereo([0] * count)
    for name in ("two_returns", "stopped_return"):
        values = stereo([0] * 128)
        if name == "two_returns":
            values[48] = (round(12000 * 10 ** -.3), 0)
        values[96] = (0, 1200)
        signals[name] = values
    signals["room_distance"] = stereo([round(12000 / math.sqrt(2) / 6), 0])
    return signals


def velocity_cases():
    def single(value):
        return struct.unpack("<f", struct.pack("<f", value))[0]
    signals = {}
    unit = 48000 * 4096
    speed = single(111.548553)
    for name, source, listener, scale in (
        ("stationary", 0, 0, 1), ("approaching", -32, 10, 1), ("receding", 65, -8, .5),
        ("zero_scale", 65, -8, 0), ("upper_doppler", -200, 0, 1), ("lower_doppler", 100, -110, 1),
    ):
        ratio = single(single(speed + listener) / max(.001, single(speed + source)))
        cents = single(single(math.log(max(.125, min(4, ratio)))) * single(1731.234))
        pitch = int(single(single(scale * cents * single(4096 / 1200)) - 501))
        step = round(unit * 2 ** (pitch / 4096))
        values = []
        for i in range(257):
            frame, fraction = divmod(i * step, unit)
            values.append(round(tone(frame) + (tone(frame + 1) - tone(frame)) * fraction / unit))
        signals[name] = stereo(values)
    return signals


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


def check_cached_packet(samples, output, channels):
    markers = re.search(rf"^CACHED {channels} (\d+) (\d+)$", output, re.M)
    if not markers:
        raise RuntimeError(f"missing game cache interval for {channels} channels")
    start, stop = map(int, markers.groups())
    if not 0 <= start <= stop <= len(samples) or stop - start != 215 * 48:
        raise RuntimeError(f"game cache interval differs for {channels} channels")

    first, second = (4096, 4096), (-8192, -8192)
    if channels == 2:
        first, second = (4096, -2048), (-8192, 1024)
    boundary, frames = 72 * 64, 144 * 64
    for i, actual in enumerate(samples[start:stop]):
        source, fraction = divmod(i * 44100, 48000)
        if source == boundary - 1:
            expected = tuple(a + round((b - a) * fraction / 48000) for a, b in zip(first, second))
        elif source < boundary:
            expected = first
        elif source < frames:
            expected = second
        else:
            expected = (0, 0)
        if actual != expected:
            raise RuntimeError(f"game cache frame {i} ({channels} channels): got {actual}, expected {expected}")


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
        for channels in (1, 2):
            check_cached_packet(samples, result.stdout, channels)
        wave.replace(OUT / "game-impulse.wav")
        for args, frames in (([], []), (["samples"], expected["sum"] + stereo([0] * 257))):
            run([OUT / "mixer_test", "cut", *args], log, env=recording)
            if wave_samples(wave) != frames:
                raise RuntimeError("interrupted capture differs from the completed mixer writes")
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
            f"output: 9 of 9 passed (default silence, wave selection, two headers, {matched} game impulse frames, mono and stereo cache, "
            "interrupted empty and populated captures)",
            f"host: 2 of 2 passed (missing-library fallback and installed-library open/close: {pulse_result})"]


def check_diffusion(name, samples):
    count = 24000 if name == "diffuse_tail" else 192
    if len(samples) != count or any(frame != (0, 0) for frame in samples[:96]):
        raise RuntimeError(f"{name}: late onset differs")
    first = round(12000 * (.8 * .7) ** 2)
    if samples[96] != (first, first):
        raise RuntimeError(f"{name}: expected the two series all-passes at the first arrival")
    if count == 24000:
        energy = [sum(l*l + r*r for l, r in samples[i:i+4000]) for i in (2000, 10000, 18000)]
        different = sum(l != r for l, r in samples[2000:12000])
        if not energy[0] > energy[1] > energy[2] > 0 or different < 500:
            raise RuntimeError(f"{name}: tail energy {energy}, {different} differing stereo frames")


def processing_checks(env, log):
    expected = {**filter_cases(), **modulation_cases(), **environment_cases(), **room_cases(), **velocity_cases()}
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        directory = Path(tmp)
        default = capture("processing_test", [], directory, env, log)
        if list(directory.iterdir()) or default.stderr or "OUTPUT 0 0" not in default.stdout.splitlines():
            raise RuntimeError("processed voices opened an output in the default configuration")
        wave = directory / "processing.wav"
        result = capture("processing_test", [], directory, dict(env, HALO2_PORT_SOUND_WAV=str(wave)), log)
        samples = wave_samples(wave)
        spans = re.findall(r"^SPAN (\w+) (\d+) (\d+)$", result.stdout, re.M)
        if len(spans) != len(expected) or {name for name, _, _ in spans} != expected.keys():
            raise RuntimeError("processing spans differ from the reference")
        end = 0
        for name, start, count in spans:
            start, count = int(start), int(count)
            values = expected[name]
            if start != end or start + count > len(samples) or (values is not None and len(values) != count):
                raise RuntimeError(f"{name}: invalid processing interval")
            if values is None:
                check_diffusion(name, samples[start:start+count])
                end += count
                continue
            tolerance = 0 if name in ("room_floor", "cleared_tail", "reloaded_tail", "muted_direct", "osc_pause") else 1
            for i, value in enumerate(values):
                actual = samples[start + i]
                if any(abs(x - y) > tolerance for x, y in zip(actual, value)):
                    raise RuntimeError(f"{name} frame {i}: got {actual}, expected {value}")
            end += count
        if end != len(samples):
            raise RuntimeError("extra frames at processing capture close")
        split = directory / "split.wav"
        capture("processing_test", ["split"], directory, dict(env, HALO2_PORT_SOUND_WAV=str(split)), log)
        if split.read_bytes() != wave.read_bytes():
            other = wave_samples(split)
            at = next((i for i, pair in enumerate(zip(samples, other)) if pair[0] != pair[1]),
                      min(len(samples), len(other)))
            raise RuntimeError(f"irregular frame pumps changed the processing capture at frame {at}")
        wave.replace(OUT / "processing-check.wav")
    return len(expected), end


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
    processing = []
    if "processing" in tests:
        processing = [obj for obj in support if obj != callers["unknown_21e330"]]
        processing += [compile_one(game, SOUND / "parameters_test.cpp", "test_", log),
                       compile_one(game, SOUND / "velocity_test.cpp", "test_", log),
                       game_support(game, "unknown_219880", log), game_support(game, "unknown_2197f0", log)]
    objects = link_objects(list(dict.fromkeys([*native, *runtime, observe, *tests.values(), *support,
                                               *processing])), nm, log)
    report = [census, f"ABI: {len(exports)} named calls and the per-frame counter match the game objects"]
    passed, failed = set(), set()
    ok = True
    env = dict(os.environ, HALO2_PORT_ROOT=str(OUT / "host"), HALO2_PORT_GAMEPADS="0")
    for key in ("HALO2_PORT_SOUND_WAV", "HALO2_PORT_SOUND_OUTPUT", "SOUND_TEST_HIDE_PULSE"):
        env.pop(key, None)
    fixture_checks = 0
    for family, test in tests.items():
        binary = OUT / (family + "_test")
        inputs = [test, observe, *native, *runtime]
        if family == "game":
            inputs += support
        elif family == "processing":
            inputs += processing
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
        checks = p.stdout.count('PASS ')
        fixture_checks += checks
        report.append(f"{family}: {len(group - failed)} distinct calls passing, {checks} checks passed")
    passed -= failed
    missing = sorted(expected - passed)
    if "mixer" in tests and ok and not failed:
        report.extend(output_checks(env, log))
        total = fixture_checks + len(mix_reference()) + 11
        if "processing" in tests:
            count, frames = processing_checks(env, log)
            report.append(f"processing: {count} of {count} stereo spans match ({frames} frames)")
            report.append("processing output: 2 of 2 passed (silent default and byte-identical irregular pumps)")
            total += count + 2
        report.append(f"Total: {total} checks passed")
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
